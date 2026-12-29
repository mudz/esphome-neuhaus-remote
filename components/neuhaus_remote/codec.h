#pragma once
// Calculates the frames of a remote from its ID and a key number, and reads them back. See docs/protocol.md.
// Plain C++ without ESPHome, so it can be tested on a PC (tests/).
#include <cstdint>
#include <cstring>
#include "learner.h"

namespace esphome {
namespace neuhaus_remote {

struct Packet {
  uint8_t remote_id;
  uint8_t key;
  int channel;  // index of the frequency: 0 = 2405, 1 = 2419, 2 = 2476 MHz
};

class Codec {
 public:
  // Bit errors that are repaired. More are possible, but then noise could look like a remote
  static const int MAX_REPAIRED = 8;

  static void encode(const Packet &packet, uint8_t *frame) {
    uint8_t data[DATA_LEN] = {DATA_LEN, packet.remote_id, packet.key, channel_number_(packet.channel)};
    data[4] = data[0] + data[1] + data[2] + data[3];
    uint16_t crc = crc_(data);
    data[5] = crc >> 8;
    data[6] = crc;

    uint8_t coded[CODED_LEN] = {};
    int state = 0;
    for (int i = 0; i < BITS; i++) {
      int pair = output_(state, get_(data, i));
      set_(coded, 2 * i, pair >> 1);
      set_(coded, 2 * i + 1, pair & 1);
      state = next_(state, get_(data, i));
    }
    memcpy(frame, HEADER, sizeof(HEADER));
    interleave_(coded, frame + sizeof(HEADER));
    whiten_(frame + sizeof(HEADER));
  }

  // False if this is not a valid frame of a remote
  static bool decode(const uint8_t *frame, Packet *packet) {
    uint8_t received[CODED_LEN], coded[CODED_LEN];
    memcpy(received, frame + sizeof(HEADER), CODED_LEN);
    whiten_(received);
    interleave_(received, coded);

    // Viterbi: the data whose code has the fewest different bits. The last two bits of each path are its state
    int errors[4] = {0, 1000, 1000, 1000};
    uint64_t path[4] = {};
    for (int i = 0; i < BITS; i++) {
      int pair = get_(coded, 2 * i) << 1 | get_(coded, 2 * i + 1);
      int new_errors[4] = {10000, 10000, 10000, 10000};
      uint64_t new_path[4] = {};
      for (int state = 0; state < 4; state++) {
        for (int bit = 0; bit < 2; bit++) {
          int e = errors[state] + __builtin_popcount(output_(state, bit) ^ pair);
          int to = next_(state, bit);
          if (e < new_errors[to]) {
            new_errors[to] = e;
            new_path[to] = path[state] << 1 | bit;
          }
        }
      }
      memcpy(errors, new_errors, sizeof(errors));
      memcpy(path, new_path, sizeof(path));
    }
    // The code says little about the last bits, so try all four ends. Sum and CRC accept at most the right one
    for (int state = 0; state < 4; state++)
      if (errors[state] <= MAX_REPAIRED && parse_(path[state], packet))
        return true;
    return false;
  }

 protected:
  static bool parse_(uint64_t bits, Packet *packet) {
    uint8_t data[DATA_LEN];
    for (int i = 0; i < DATA_LEN; i++)
      data[i] = bits >> (8 * (DATA_LEN - 1 - i));
    if (data[0] != DATA_LEN || data[4] != (uint8_t) (data[0] + data[1] + data[2] + data[3]) ||
        crc_(data) != (data[5] << 8 | data[6]))
      return false;
    packet->remote_id = data[1];
    packet->key = data[2];
    for (packet->channel = 0; packet->channel < CHANNELS; packet->channel++)
      if (channel_number_(packet->channel) == data[3])
        return true;
    return false;
  }

  static constexpr uint8_t HEADER[2] = {0x20, 0xCC};
  static const int DATA_LEN = 7;  // length, remote ID, key, channel, sum, CRC (2)
  static const int CODED_LEN = 2 * DATA_LEN;
  static const int BITS = 8 * DATA_LEN;
  static_assert(sizeof(HEADER) + CODED_LEN == FRAME_LEN, "frame length");

  static uint8_t channel_number_(int channel) { return channel == 0 ? 1 : channel == 1 ? 0 : 2; }
  static int get_(const uint8_t *data, int bit) { return (data[bit / 8] >> (7 - bit % 8)) & 1; }
  static void set_(uint8_t *data, int bit, int value) { data[bit / 8] |= value << (7 - bit % 8); }

  // Convolutional code (7,5): state = the last two bits, the newer one first
  static int next_(int state, int bit) { return bit << 1 | state >> 1; }
  static int output_(int state, int bit) {
    int newer = state >> 1, older = state & 1;
    return (bit ^ newer ^ older) << 1 | (bit ^ older);
  }
  // Each 16 bits are a 4 x 4 table: write rows, read columns. The same again undoes it
  static void interleave_(const uint8_t *in, uint8_t *out) {
    memset(out, 0, CODED_LEN);
    for (int i = 0; i < CODED_LEN * 8; i++)
      set_(out, i / 16 * 16 + i % 4 * 4 + i % 16 / 4, get_(in, i));
  }
  // PN9 sequence. The same again undoes it
  static void whiten_(uint8_t *data) {
    int s = 0x1FF;
    for (int i = 0; i < CODED_LEN * 8; i++) {
      data[i / 8] ^= (s & 1) << (7 - i % 8);
      s = s >> 1 | ((s ^ s >> 5) & 1) << 8;
    }
  }
  // CRC-16 (0x1021, start 0xFFFF) over 19 90 12 20 CC and the first 5 bytes. 0x4890 is its value after 19 90 12 20 CC
  static uint16_t crc_(const uint8_t *data) {
    uint16_t crc = 0x4890;
    for (int i = 0; i < DATA_LEN - 2; i++) {
      crc ^= data[i] << 8;
      for (int bit = 0; bit < 8; bit++)
        crc = crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1;
    }
    return crc;
  }
};

}  // namespace neuhaus_remote
}  // namespace esphome
