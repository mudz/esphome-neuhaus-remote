// The upper and lower light against a simulated lamp.
// g++ -std=c++17 -Itests/mocks -o /tmp/test_dual_light tests/test_dual_light.cpp
// components/neuhaus_remote/neuhaus_dual_light.cpp && /tmp/test_dual_light
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "../components/neuhaus_remote/neuhaus_dual_light.h"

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
static const float COLD = 200, WARM = 455;
static uint32_t now_ms = 5000;
namespace esphome {
uint32_t millis() { return now_ms; }
}  // namespace esphome

// What the real lamp does with a key (tried out on a PURE Clipse)
struct Lamp {
  bool on{false}, night{false};
  int lit{3};    // 1 lower, 2 upper
  int focus{3};  // what the step keys change
  uint32_t focus_at{0}, timeout{3000};
  int level[2]{STEPS, STEPS}, color[2]{7, 7};
  std::vector<std::string> keys;
  bool ever_dark[2]{false, false};
  void receive(const std::string &key, uint32_t ms) {
    this->keys.push_back(key);
    if (this->focus != 3 && now_ms - this->focus_at > this->timeout)
      this->focus = 3;
    now_ms += ms;
    if (key == "ON" || key == "OFF")
      this->on = key == "ON";
    if (!this->on)
      return;
    if (key == "NIGHT") {
      this->night = true;
      this->lit = 2;
      this->level[1] = 0;
      this->color[1] = STEPS;
      this->level[0] = 5;  // unknown to us
    }
    if (key == "BOTH") {
      this->night = false;
      this->lit = this->focus = 3;
    }
    if (key == "UP_LIGHT" || key == "DOWN_LIGHT") {
      this->lit = key == "UP_LIGHT" ? 2 : 1;
      this->focus = 3;
    }
    if (key == "SELECT" && this->lit == 3) {
      this->focus = this->focus == 1 ? 2 : 1;
      this->focus_at = now_ms;
    }
    for (int i = 0; i < 2; i++) {
      if (!(this->lit & (1 << i)))
        this->ever_dark[i] = true;
      if (!(this->lit & (1 << i)) || !(this->focus & (1 << i)))
        continue;
      auto move = [](int &value, int change) { value = std::max(0, std::min(STEPS, value + change)); };
      if (this->focus != 3)
        this->focus_at = now_ms;  // keeps the choice alive
      move(this->level[i], (key == "PLUS") - (key == "MINUS"));
      move(this->color[i], (key == "WARMER") - (key == "COLDER"));
    }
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
void Remote::send(const std::string &name, uint32_t ms) { lamp->receive(name, ms); }
void Remote::press(const std::string &name, uint32_t ms) {
  this->send(name, ms);
  this->on_step_.call(name);
}
}  // namespace neuhaus_remote
}  // namespace esphome

static float brightness(int level) { return 0.01f + 0.99f * level / STEPS; }
static float mireds(int color) { return COLD + (WARM - COLD) * color / STEPS; }

struct Setup {
  Lamp real;
  Remote remote{nullptr, "test", ""};
  NeuhausDualLight main;
  NeuhausPartLight upper, lower;
  light::LightState main_state{&main}, upper_state{&upper}, lower_state{&lower};
  explicit Setup(bool on = true, uint32_t timeout = 3000) {
    lamp = &this->real;
    this->real.on = on;
    this->real.timeout = timeout;
    this->main.set_range(STEPS, COLD, WARM);
    this->main.set_part(UPPER, &this->upper);
    this->main.set_part(LOWER, &this->lower);
    this->main.set_remote(&this->remote);
    for (auto *state : this->states()) {
      state->remote_values = {on, 1.0f, mireds(7)};
      state->pending = true;
    }
    this->run();
  }
  std::vector<light::LightState *> states() { return {&this->main_state, &this->upper_state, &this->lower_state}; }
  void once() {
    now_ms += 7;
    for (auto *state : this->states())
      state->loop();
    this->main.loop();
  }
  void run(int loops = 3000) {
    for (int i = 0; i < loops; i++)
      this->once();
  }
  void turn_on(light::LightState &state, int level = -1, int color = -1) {
    auto call = state.make_call();
    call.set_state(true);
    if (level >= 0)
      call.set_brightness(brightness(level));
    if (color >= 0)
      call.set_color_temperature(mireds(color));
    call.perform();
  }
  void turn_off(light::LightState &state) {
    auto call = state.make_call();
    call.set_state(false);
    call.perform();
  }
  void hear(const std::string &key) {
    const auto sent = this->real.keys.size();
    this->remote.press(key, 200);
    this->run();
    CHECK(this->real.keys.size() == sent + 1);  // listening never makes us send
  }
  // Entities and lamp agree
  void check(int line) {
    const Lamp &r = this->real;
    bool ok = this->main_state.remote_values.on == r.on;
    light::LightState *parts[] = {&this->lower_state, &this->upper_state};
    for (int i = 0; i < 2; i++) {
      const bool lit = r.on && (r.lit & (1 << i));
      ok &= parts[i]->remote_values.on == lit;
      if (lit) {
        ok &= std::fabs(parts[i]->remote_values.brightness - brightness(r.level[i])) < 0.01f;
        ok &= std::fabs(parts[i]->remote_values.mireds - mireds(r.color[i])) < 1;
      }
    }
    if (!ok) {
      printf("FAILED line %d: lamp on %d lit %d level %d/%d color %d/%d, shown %d%d%d %.2f/%.2f %.0f/%.0f\n", line,
             r.on, r.lit, r.level[0], r.level[1], r.color[0], r.color[1], this->main_state.remote_values.on,
             parts[0]->remote_values.on, parts[1]->remote_values.on, parts[0]->remote_values.brightness,
             parts[1]->remote_values.brightness, parts[0]->remote_values.mireds, parts[1]->remote_values.mireds);
      failed++;
    }
  }
};
#define AGREE(s) (s).check(__LINE__)

int main() {
  {  // nothing is sent at boot
    Setup s;
    CHECK(s.real.keys.empty());
    AGREE(s);
  }
  for (uint32_t timeout : {2600u, 3000u, 5000u}) {  // one light alone, the other one stays lit and unchanged
    Setup s(true, timeout);
    s.turn_on(s.upper_state, 3);
    s.run();
    CHECK(s.real.level[1] == 3 && s.real.level[0] == STEPS && !s.real.ever_dark[0] && !s.real.ever_dark[1]);
    AGREE(s);
    s.turn_on(s.lower_state, 1, 2);
    s.run();
    CHECK(s.real.level[1] == 3 && s.real.color[1] == 7 && s.real.level[0] == 1 && s.real.color[0] == 2);
    CHECK(!s.real.ever_dark[0] && !s.real.ever_dark[1]);
    AGREE(s);
    // the main light brings both to one value, and leaves the color alone
    s.turn_on(s.main_state, 9);
    s.run();
    CHECK(s.real.level[0] == 9 && s.real.level[1] == 9 && s.real.color[0] == 2 && s.real.color[1] == 7);
    AGREE(s);
  }
  {  // what is lit
    Setup s;
    s.turn_off(s.lower_state);
    s.run();
    CHECK(s.real.on && s.real.lit == 2);
    AGREE(s);
    s.turn_on(s.main_state, 4);  // only the lit light
    s.run();
    CHECK(s.real.level[1] == 4 && s.real.level[0] == STEPS && s.real.count("SELECT") == 0);
    AGREE(s);
    s.turn_off(s.upper_state);
    s.run();
    CHECK(!s.real.on);
    AGREE(s);
    s.turn_on(s.lower_state);
    s.run();
    CHECK(s.real.on && s.real.lit == 1);
    AGREE(s);
    s.turn_off(s.main_state);
    s.run();
    AGREE(s);
    s.turn_on(s.main_state);  // everything
    s.run();
    CHECK(s.real.on && s.real.lit == 3);
    AGREE(s);
  }
  {  // scene: all three at once, in any order
    Setup s;
    s.turn_off(s.lower_state);
    s.turn_off(s.upper_state);
    s.turn_off(s.main_state);
    s.run();
    CHECK(!s.real.on);
    s.turn_on(s.upper_state, 2);
    s.turn_on(s.lower_state, 10);
    s.run();
    CHECK(s.real.on && s.real.lit == 3 && s.real.level[1] == 2 && s.real.level[0] == 10);
    AGREE(s);
  }
  {  // the original remote
    Setup s;
    s.hear("UP_LIGHT");
    AGREE(s);
    s.hear("MINUS");
    s.hear("COLDER");
    AGREE(s);
    s.hear("BOTH");
    AGREE(s);
    s.remote.press("SELECT", 200);
    s.remote.press("MINUS", 200);
    s.remote.press("SELECT", 200);
    s.remote.press("MINUS", 200);
    s.remote.press("MINUS", 200);
    s.run();
    CHECK(s.real.level[0] == STEPS - 1 && s.real.level[1] == STEPS - 3);
    AGREE(s);
    s.hear("OFF");
    AGREE(s);
    s.hear("ON");
    AGREE(s);
  }
  {  // our own command right after SELECT on the remote
    Setup s;
    s.remote.press("SELECT", 200);
    s.turn_on(s.upper_state, 8);
    s.run();
    CHECK(s.real.level[1] == 8 && s.real.level[0] == STEPS);
    AGREE(s);
  }
  {  // night light and back
    Setup s;
    s.turn_on(s.main_state, 8, 3);
    s.run();
    s.hear("NIGHT");
    AGREE(s);
    s.turn_on(s.main_state);
    s.run();
    CHECK(!s.real.night && s.real.lit == 3);
    CHECK(s.real.level[0] == 8 && s.real.level[1] == 8 && s.real.color[0] == 3 && s.real.color[1] == 3);
    AGREE(s);
  }
  {  // a big change of brightness and color: still one choice
    Setup s;
    s.turn_on(s.upper_state, 0, STEPS);
    s.run();
    CHECK(s.real.level[1] == 0 && s.real.color[1] == STEPS && s.real.level[0] == STEPS && s.real.color[0] == 7);
    CHECK(s.real.count("SELECT") == 2 && s.real.count("BOTH") == 0);
    AGREE(s);
  }
  {  // dragging the slider: one choice, not one per value (the lamp blinks at every SELECT)
    Setup s;
    for (int level = STEPS - 1; level >= 10; level--) {
      s.turn_on(s.upper_state, level);
      s.run(30);
    }
    s.run();
    CHECK(s.real.level[1] == 10 && s.real.level[0] == STEPS);
    CHECK(s.real.count("SELECT") == 2 && s.real.count("BOTH") == 0);
    AGREE(s);
  }
  {  // drift is removed at the ends
    Setup s;
    s.turn_on(s.main_state, 7);
    s.run();
    s.real.level[0] = 9;
    s.real.level[1] = 4;
    s.turn_on(s.main_state, STEPS);
    s.run();
    CHECK(s.real.level[0] == STEPS && s.real.level[1] == STEPS);
    AGREE(s);
  }
  srand(getenv("SEED") ? atoi(getenv("SEED")) : 1);
  for (int round = 0; round < 300; round++) {  // anything, also in the middle of something else
    Setup s(rand() % 2, 2600 + rand() % 3000);
    for (int i = 0; i < 25; i++) {
      auto &state = *s.states()[rand() % 3];
      if (rand() % 4 == 0) {
        s.turn_off(state);
      } else {
        s.turn_on(state, rand() % 2 ? rand() % (STEPS + 1) : -1, rand() % 3 == 0 ? rand() % (STEPS + 1) : -1);
      }
      s.run(rand() % 2 ? rand() % 40 : 1500);
    }
    s.run();
    const auto sent = s.real.keys.size();
    s.run();
    CHECK(sent == s.real.keys.size());
    s.check(1000 + round);
    if (failed > 8)
      break;
  }
  printf(failed ? "%d checks failed\n" : "all ok\n", failed);
  return failed != 0;
}
