// g++ -std=c++17 -Wall -Wextra -o /tmp/test_learner tests/test_learner.cpp && /tmp/test_learner
#include "../components/neuhaus_remote/learner.h"
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace esphome::neuhaus_remote;

static int failed = 0;
#define CHECK(x)                                    \
  do {                                              \
    if (!(x)) {                                     \
      printf("FAILED line %d: %s\n", __LINE__, #x); \
      failed++;                                     \
    }                                               \
  } while (0)

// Made-up codes: remote and key number spread over the bytes
static void frame(int remote, int key, int ch, uint8_t *f) {
  for (int i = 0; i < FRAME_LEN; i++)
    f[i] = i < ADDRESS_LEN ? 0x10 * (remote + 1) + i : (key + 1) * 17 + ch * 5 + i * 3;
}
static std::mt19937 rng(1);

// Receiver listens 70 ms per channel; the remote sends every 21 ms on each. Every third frame has a bit error;
// `bad`: every frame has 1 to 3.
static uint32_t hold(Learner &l, int remote, int key, uint32_t t, uint32_t ms, int only_ch = -1, bool bad = false,
                     bool perfect = false) {
  uint32_t end = t + ms;
  for (int n = 0; t < end; t += 21, n++) {
    int ch = (t / 70) % CHANNELS;
    if (only_ch >= 0 && ch != only_ch)
      continue;
    uint8_t f[FRAME_LEN];
    frame(remote, key, ch, f);
    for (int e = perfect ? 0 : bad ? 1 + rng() % 3 : n % 3 == 0; e > 0; e--)
      f[rng() % FRAME_LEN] ^= 1 << (rng() % 8);
    l.add(ch, f, t);
  }
  return end;
}
static bool wait(Learner &l, uint32_t &t, Learned &r) {
  for (uint32_t end = t + 3000; t < end; t += 10)
    if (l.poll(t, &r))
      return true;
  return false;
}

int main() {
  Learned r;
  {  // two keys, then the first one again
    Learner l;
    uint32_t t = 1000;
    t = hold(l, 0, 0, t, 2000);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::OK && r.index == 0);
    for (int ch = 0; ch < CHANNELS; ch++) {
      uint8_t f[FRAME_LEN];
      frame(0, 0, ch, f);
      CHECK(memcmp(r.address, f, ADDRESS_LEN) == 0);
      CHECK(memcmp(r.body[ch], f + ADDRESS_LEN, BODY_LEN) == 0);
    }
    t = hold(l, 0, 1, t, 2000);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::OK && r.index == 1);
    t = hold(l, 0, 0, t, 2000);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::DUPLICATE && r.index == 0);
    t = hold(l, 1, 2, t, 2000);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::OTHER_REMOTE);
    CHECK(l.keys().size() == 2);
    l.reset();
    CHECK(l.keys().empty());
  }
  {  // held too short, or one channel only
    Learner l;
    uint32_t t = 0;
    t = hold(l, 0, 0, t, 180);
    if (wait(l, t, r))
      CHECK(r.status == Learned::INCOMPLETE);
    t = hold(l, 0, 0, t, 3000, 1);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::INCOMPLETE);
    CHECK(l.keys().empty());
  }
  {  // weak signal: no frame without errors, the code must still be exact
    int ok = 0;
    for (int i = 0; i < 200; i++) {
      Learner l;
      uint32_t t = 0;
      t = hold(l, 0, i % 12, t, 2000, -1, true);
      CHECK(wait(l, t, r));
      if (r.status != Learned::OK)
        continue;
      ok++;
      for (int ch = 0; ch < CHANNELS; ch++) {
        uint8_t f[FRAME_LEN];
        frame(0, i % 12, ch, f);
        CHECK(memcmp(r.address, f, ADDRESS_LEN) == 0);
        CHECK(memcmp(r.body[ch], f + ADDRESS_LEN, BODY_LEN) == 0);
      }
    }
    CHECK(ok >= 190);
  }
  {  // two short presses in a row: never a mix of both
    int learned = 0;
    for (uint32_t start = 0; start < 210; start += 14) {
      for (uint32_t first = 20; first <= 500; first += 20) {
        for (uint32_t pause : {30, 200, 500, 900}) {
          for (uint32_t second = 20; second <= 500; second += 20) {
            Learner l;
            uint32_t t = hold(l, 0, 0, 2100 + start, first, -1, false, true);
            t = hold(l, 0, 1, t + pause, second, -1, false, true);
            if (!wait(l, t, r) || r.status != Learned::OK)
              continue;
            learned++;
            int matches[2] = {};
            for (int key = 0; key < 2; key++) {
              for (int ch = 0; ch < CHANNELS; ch++) {
                uint8_t f[FRAME_LEN];
                frame(0, key, ch, f);
                matches[key] += memcmp(r.body[ch], f + ADDRESS_LEN, BODY_LEN) == 0;
              }
            }
            CHECK(matches[0] == CHANNELS || matches[1] == CHANNELS);
          }
        }
      }
    }
    CHECK(learned > 0);
  }
  {  // two keys without a pause
    Learner l;
    uint32_t t = 0;
    t = hold(l, 0, 0, t, 1500);
    t = hold(l, 0, 1, t, 1500);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::UNCLEAR);
    CHECK(l.keys().empty());
  }
  {  // a minute of noise and a bare carrier: nothing; then a key is still learned, across the 49-day rollover
    Learner l;
    uint32_t t = 0u - 60000u;
    uint8_t f[FRAME_LEN], flat[FRAME_LEN];
    memset(flat, 0xFF, sizeof(flat));
    for (int i = 0; i < 6000; i++, t += 10) {
      for (auto &b : f)
        b = rng();
      l.add(i % 3, f, t);
      l.add(i % 3, flat, t);
      CHECK(!l.poll(t, &r));
    }
    t = hold(l, 0, 3, t, 2000);
    CHECK(wait(l, t, r));
    CHECK(r.status == Learned::OK);
  }
  if (failed == 0)
    puts("all learner tests passed");
  return failed != 0;
}
