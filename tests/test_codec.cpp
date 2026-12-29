// g++ -std=c++17 -Wall -Wextra -o /tmp/test_codec tests/test_codec.cpp && /tmp/test_codec
#include "../components/neuhaus_remote/codec.h"
#include <cstdio>
#include <random>
#include <string>
using namespace esphome::neuhaus_remote;

static int failed = 0;
#define CHECK(x)                                    \
  do {                                              \
    if (!(x)) {                                     \
      printf("FAILED line %d: %s\n", __LINE__, #x); \
      failed++;                                     \
    }                                               \
  } while (0)

static std::string hex(const uint8_t *frame) {
  std::string s;
  char buf[3];
  for (int i = 0; i < FRAME_LEN; i++) {
    snprintf(buf, sizeof(buf), "%02X", frame[i]);
    s += buf;
  }
  return s;
}

int main() {
  std::mt19937 rng(1);
  uint8_t f[FRAME_LEN];
  Packet p;
  // Made-up remote 0x5A: a PURE Popup was paired with it and obeyed
  Codec::encode({0x5A, 0xCD, 0}, f);
  CHECK(hex(f) == "20CCFEB5F24B90EF4CBD8384065652D2");
  Codec::encode({0x5A, 0xD8, 1}, f);
  CHECK(hex(f) == "20CCFEB5F24BA0ABCC242249576BA2D2");
  Codec::encode({0x5A, 0xD8, 2}, f);
  CHECK(hex(f) == "20CCFEB5F24BA0ABDD34BB599E844C92");

  uint8_t address[ADDRESS_LEN];
  for (int id = 0; id < 256; id++) {
    for (int key = 0; key < 256; key++) {
      for (int ch = 0; ch < CHANNELS; ch++) {
        Codec::encode({(uint8_t) id, (uint8_t) key, ch}, f);
        if (key == 0 && ch == 0)
          memcpy(address, f, ADDRESS_LEN);
        CHECK(memcmp(address, f, ADDRESS_LEN) == 0);  // the first 6 bytes only depend on the remote
        CHECK(Codec::decode(f, &p) && p.remote_id == id && p.key == key && p.channel == ch);
        // any two bit errors are repaired
        for (int e = 0; e < 2; e++)
          f[2 + rng() % (FRAME_LEN - 2)] ^= 1 << (rng() % 8);
        CHECK(Codec::decode(f, &p) && p.remote_id == id && p.key == key && p.channel == ch);
      }
    }
  }
  {  // more errors: mostly repaired, never read as something else
    int good = 0;
    for (int n = 0; n < 100000; n++) {
      Packet sent{(uint8_t) rng(), (uint8_t) rng(), (int) (rng() % CHANNELS)};
      Codec::encode(sent, f);
      for (int e = 0; e < 5; e++)
        f[2 + rng() % (FRAME_LEN - 2)] ^= 1 << (rng() % 8);
      if (!Codec::decode(f, &p))
        continue;
      good++;
      CHECK(p.remote_id == sent.remote_id && p.key == sent.key && p.channel == sent.channel);
    }
    printf("5 bit errors: %d %% repaired\n", good / 1000);
    CHECK(good > 60000);
  }
  // noise: about 25 frames per second arrive, this is a day
  for (int n = 0; n < 2000000; n++) {
    for (auto &b : f)
      b = rng();
    CHECK(!Codec::decode(f, &p));
  }
  memset(f, 0x00, sizeof(f));
  CHECK(!Codec::decode(f, &p));
  memset(f, 0xFF, sizeof(f));
  CHECK(!Codec::decode(f, &p));
  if (failed == 0)
    puts("all codec tests passed");
  return failed != 0;
}
