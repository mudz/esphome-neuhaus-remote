// The light against a simulated lamp.
// g++ -std=c++17 -Itests/mocks -o /tmp/test_light tests/test_light.cpp components/neuhaus_remote/neuhaus_light.cpp &&
// /tmp/test_light
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include "../components/neuhaus_remote/neuhaus_light.h"

using namespace esphome;
using namespace esphome::neuhaus_remote;

static int failed = 0;
#define CHECK(x)                                    \
  do {                                              \
    if (!(x)) {                                     \
      printf("FAILED line %d: %s\n", __LINE__, #x); \
      failed++;                                     \
    }                                               \
  } while (0)

static const int STEPS = 14;
static const float COLD = 153, WARM = 370;

// What the real lamps do with a key
struct Lamp {
  bool on{false}, night{false};
  int level{STEPS}, color{STEPS / 2};
  std::vector<std::string> keys;
  void receive(const std::string &key) {
    static const std::map<std::string, int> COLOR_KEYS = {{"K_COLD", 0}, {"K_MID", 7}, {"K_WARM", STEPS}};
    this->keys.push_back(key);
    if (key == "ON" || key == "OFF")
      this->on = key == "ON";
    if (!this->on)
      return;
    if (key == "PLUS" && this->level < STEPS)
      this->level++;
    if (key == "MINUS" && this->level > 0)
      this->level--;
    if (key == "WARMER" && this->color < STEPS)
      this->color++;
    if (key == "COLDER" && this->color > 0)
      this->color--;
    if (COLOR_KEYS.count(key))
      this->color = COLOR_KEYS.at(key);
    if (key == "NIGHT") {
      this->night = true;
      this->level = 0;
      this->color = STEPS;
    }
    if (key == "BOTH")
      this->night = false;
  }
  int count(const std::string &key) const {
    int n = 0;
    for (auto &k : this->keys)
      n += k == key;
    return n;
  }
};
static Lamp *lamp;

// Remote without radio
namespace esphome {
namespace neuhaus_remote {
Remote::Remote(NeuhausRadio *radio, const std::string &name, const std::string &) : radio_(radio), name_(name) {}
void Remote::add_key(const std::string &name, const std::string &) { this->keys_.push_back({name, {}}); }
const Key *Remote::find_(const std::string &name) const {
  for (auto &key : this->keys_) {
    if (key.name == name)
      return &key;
  }
  return nullptr;
}
void Remote::send(const std::string &name, uint32_t) { lamp->receive(name); }
void Remote::press(const std::string &name, uint32_t ms) {
  this->send(name, ms);
  this->on_step_.call(name);
}
}  // namespace neuhaus_remote
}  // namespace esphome

struct Setup {
  Lamp real;
  Remote remote{nullptr, "test", ""};
  NeuhausLight light;
  light::LightState state{&light};
  explicit Setup(bool color = true, bool color_keys = false) {
    lamp = &this->real;
    for (auto *key : {"ON", "OFF", "PLUS", "MINUS", "NIGHT", "BOTH"})
      this->remote.add_key(key, "");
    if (color) {
      this->remote.add_key("WARMER", "");
      this->remote.add_key("COLDER", "");
    }
    this->light.set_range(STEPS, COLD, WARM);
    if (color_keys) {
      this->light.add_color_key("K_COLD", COLD);
      this->light.add_color_key("K_MID", (COLD + WARM) / 2);
      this->light.add_color_key("K_WARM", WARM);
    }
    this->light.set_night_exit("BOTH");
    this->light.set_remote(&this->remote);
    // state restored at boot
    this->state.remote_values = {false, 1.0f, (COLD + WARM) / 2};
    this->state.pending = true;
    this->run();
  }
  void run(int loops = 60) {
    for (int i = 0; i < loops; i++) {
      this->state.loop();
      this->light.loop();
    }
  }
  void set(bool on, float brightness = -1, float mireds = -1, int loops = 60) {
    auto call = this->state.make_call();
    call.set_state(on);
    if (brightness >= 0)
      call.set_brightness(brightness);
    if (mireds >= 0)
      call.set_color_temperature(mireds);
    call.perform();
    this->run(loops);
  }
  int level() const { return lroundf((this->state.remote_values.brightness - 0.01f) / 0.99f * STEPS); }
  int color() const { return lroundf((this->state.remote_values.mireds - COLD) / (WARM - COLD) * STEPS); }
};

int main() {
  {  // nothing is sent at boot
    Setup s;
    CHECK(s.real.keys.empty());
  }
  {  // on, dim, color, off
    Setup s;
    s.set(true);
    CHECK(s.real.on && s.real.level == STEPS);
    s.set(true, 0.5f);
    CHECK(s.real.level == 7 && s.real.color == 7);
    s.set(true, -1, WARM);
    CHECK(s.real.level == 7 && s.real.color == STEPS);
    s.set(false);
    CHECK(!s.real.on);
    CHECK(s.real.count("ON") == 1 && s.real.count("OFF") == 1);
  }
  {  // a new target while the lamp is still moving
    Setup s;
    s.set(true);
    s.set(true, 0.01f, -1, 5);
    s.set(true, 1.0f);
    CHECK(s.real.level == STEPS);
  }
  {  // both ends remove drift: the lamp missed some keys
    Setup s;
    s.set(true);
    s.real.level = STEPS - 3;
    s.set(true, 0.5f);
    CHECK(s.real.level == 4);
    s.set(true, 1.0f);
    CHECK(s.real.level == STEPS);
  }
  {  // asking for the same end again always gets there, however far the lamp is off; also on the first use after boot
    for (float end : {0.01f, 1.0f}) {
      Setup s;
      s.real.level = 5;
      s.set(true, end);
      CHECK(s.real.level == (end < 0.5f ? 0 : STEPS));
      s.real.level = 5;
      s.set(true, end);
      CHECK(s.real.level == (end < 0.5f ? 0 : STEPS));
    }
    Setup s;
    s.set(true, -1, WARM);
    s.real.color = 2;
    s.set(true, -1, WARM);
    CHECK(s.real.color == STEPS);
    Setup k(true, true);
    k.set(true, -1, COLD);
    k.real.color = 9;
    k.set(true, -1, COLD);
    CHECK(k.real.color == 0);
  }
  {  // a transition is one command, also when it changes on the way
    Setup s;
    s.set(true);
    s.real.keys.clear();
    auto call = s.state.make_call();
    call.set_brightness(0.5f);
    call.set_transition_length(40);
    call.perform();
    s.run(4);
    CHECK(s.real.count("MINUS") == 4);
    call = s.state.make_call();
    call.set_brightness(0.8f);
    call.set_transition_length(20);
    call.perform();
    s.run();
    CHECK(s.real.count("ON") == 0 && s.real.level == 11);
    s.set(true);
    CHECK(s.real.count("ON") == 1);
  }
  {  // the original remote is followed, nothing is sent back
    Setup s;
    s.set(true);
    s.real.keys.clear();
    for (int i = 0; i < 4; i++)
      s.remote.press("MINUS", 200);
    s.remote.press("WARMER", 200);
    s.run();
    CHECK(s.level() == STEPS - 4 && s.color() == 8);
    CHECK(s.real.keys.size() == 5);
    s.remote.press("OFF", 300);
    s.run();
    CHECK(!s.state.remote_values.on && s.real.keys.size() == 6);
  }
  {  // night light, then "on" brings back the old values
    Setup s;
    s.set(true, 0.5f);
    s.remote.press("NIGHT", 300);
    s.run();
    CHECK(s.level() == 0 && s.color() == STEPS);
    s.set(true);
    CHECK(!s.real.night && s.real.level == 7 && s.real.color == 7);
    CHECK(s.level() == 7 && s.color() == 7);
  }
  {  // color keys: direct if exact, otherwise the nearest one plus steps
    Setup s(true, true);
    s.set(true);
    s.real.keys.clear();
    s.set(true, -1, WARM);
    CHECK(s.real.color == STEPS && s.real.keys.size() == 1);
    s.real.keys.clear();
    s.set(true, -1, COLD + (WARM - COLD) * 2 / STEPS);
    CHECK(s.real.color == 2 && s.real.count("K_COLD") == 1 && s.real.count("WARMER") == 2);
  }
  {  // remote without color keys at all
    Setup s(false);
    CHECK(s.light.get_traits().modes[0] == light::ColorMode::BRIGHTNESS);
    s.set(true, 0.01f);
    CHECK(s.real.level == 0 && s.real.count("WARMER") + s.real.count("COLDER") == 0);
  }
  if (failed == 0)
    puts("all light tests passed");
  return failed != 0;
}
