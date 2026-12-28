# Radio protocol

Found by recording the remotes of a Neuhaus PURE Clipse and a PURE Popup with a CC2500 and an ESP32-C6 running
[ESP-SDR](https://github.com/ESPARGOS/esp-sdr). The first remote is marked "Neuhaus Lighting Group, Type E0040155,
2.4 GHz". Other models may differ.

| Property | Value |
|---|---|
| Channels | 2405, 2419 and 2476 MHz |
| Modulation | 2-FSK, 250 kBaud, about ±228 kHz deviation |
| Frame | 20 bytes, sent once every 21.14 ms on each channel while a key is held |
| Security | none: fixed codes, no counter |

## What it looks like

![Recording of one frame and its first 32 bits](images/signal.png)

Both parts are real recordings made with ESP-SDR.

- **Top:** a whole frame. It is averaged over 16 bits at a time on purpose, so the key code cannot be read from it.
  The wide pattern between 250 and 500 µs is probably caused by the receiver, not by the remote.
- **Bottom:** the start of a frame. The remote first sends a steady tone for about 85 µs, then switches between a high and
  a low tone for each bit. This project sends 64 µs of low tone instead of the steady one, and both lamps accept it.

## Frame

```
55 19 90 12 | aa aa aa aa aa aa | kk kk kk kk kk kk kk kk kk kk
fixed         address             key code
```

- **Fixed part:** the same on both remotes. The CC2500 uses `90 12` as sync word.
- **Address:** 6 bytes. The first 4 were the same on both remotes, the last 2 were different.
- **Key code:** 10 bytes, different for each key, each channel **and** each remote. A key therefore has three codes.
  They look scrambled; how they are calculated is not known. That is why this project learns them instead.

**Pairing:** according to the manual, a lamp is paired by pressing ON on the remote within 5 seconds after it gets power. It
flashes once to confirm. One remote can control any number of lamps, but a lamp only obeys one remote. Presumably the lamp
remembers the address of the remote; this step was not recorded. This project uses the address and codes of the already
paired remote, so it does not have to be paired itself.

There is no known checksum, and reception is rarely perfect: at -65 to -75 dBm only about one frame in four
arrived without a bit error. Two different keys of a remote differ in at least 19 of 128 bits. Learn mode therefore
collects all frames within 6 bits of each other, takes the majority for each bit, and needs at least 5 frames on each
channel.

## Behavior of the lamps

- They send nothing back.
- One brightness or color step takes 200 ms while a key is held. The PURE Clipse has 14 steps, the PURE Popup 11.
- Without power they keep brightness and color. When power returns they are always on.
- One remote has keys for fixed colors (2200, 3000, 4000 and 5000 K), the other one has keys for the upper and lower light.

### Upper and lower light (PURE Clipse)

- One key each turns on only the upper light, only the lower light, or both. Pressing the same key again changes nothing.
- Each light keeps its own brightness and color. After off and on, the last choice comes back.
- While both are on, `SELECT` chooses which one the step keys change: first the lower, then the upper, then the lower
  again. The lamp blinks each time.
- The lamp forgets this choice after a few seconds without a key press. The key for both resets it at once.
- If a lamp gets `ON` in the first seconds after power returns, it blinks.

## CC2500 settings

The chip sends and receives fixed-length packets without its own preamble and CRC. The first four bytes are part of the
data when sending. All register values are in
[`neuhaus_remote.cpp`](../components/neuhaus_remote/neuhaus_remote.cpp).
