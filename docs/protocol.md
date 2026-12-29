# How the codes work

[← Back to the overview](../README.md)

## In short

Each key press is a short message that says two things:

1. **Who is speaking:** the ID of the remote, a number from 0 to 255. The lamp remembers one ID and ignores all others.
2. **What to do:** the number of the key, for example `D6` for brighter.

![How a code is built: message, preparation for radio, on air](images/code.svg)

Everything else follows from these two numbers and the channel. The length, sum and CRC let the lamp detect a broken
message. After that, three standard steps prepare it for radio. They make the code look random, but they are not encryption:
anyone who knows the steps can undo them. That is why one key press is enough to know the whole remote.

The rest of this page has the details, for example to build the same for another platform.

## Radio

This applies to the remotes of the Neuhaus PURE Clipse (marked "Type E0040155") and the PURE Popup. Other models may
differ.

| Property | Value |
|---|---|
| Channels | 2405, 2419 and 2476 MHz |
| Modulation | 2-FSK, 250 kBaud, about ±228 kHz deviation |
| Frame | 20 bytes, sent once every 21.14 ms on each channel while a key is held |
| Security | none: no encryption, no counter |

## What it looks like

![Recording of one frame and its first 32 bits](images/signal.png)

- **Top:** a whole frame, smoothed.
- **Bottom:** the start of a frame. After a short steady tone, the remote switches between a high and a low tone for each
  bit.

## Frame

```text
55 19 90 12 20 CC | cc cc cc cc cc cc cc cc cc cc cc cc cc cc
fixed               7 bytes of data, coded into 14
```

The CC2500 uses `90 12` as sync word. The data:

| Byte | Content |
|---|---|
| 0 | Length, always `07` |
| 1 | Remote ID |
| 2 | Key number, see below |
| 3 | Channel: 2405 MHz = `01`, 2419 MHz = `00`, 2476 MHz = `02` |
| 4 | Sum of bytes 0 to 3 |
| 5, 6 | CRC-16, polynomial `0x1021`, start value `0xFFFF`, over `19 90 12 20 CC` and bytes 0 to 4 |

They are sent, highest bit first, after three steps:

1. **Error correction:** convolutional code with rate 1/2 and constraint length 3, polynomials 7 and 5 (octal), starting at
   zero. Each bit becomes two, so the 7 bytes become 14.
2. **Interleaving:** each 16 bits are written into a 4 x 4 table row by row and read column by column.
3. **Whitening:** XOR with the PN9 sequence (x⁹ + x⁵ + 1, starting with all ones): `FF 87 B8 59 ...`

[`codec.h`](../components/neuhaus_remote/codec.h) does this in both directions.

### Key numbers

| Number | PURE Clipse | PURE Popup |
|---|---|---|
| `D1` | upper light | 4000 K |
| `D2` | lower light | 2200 K |
| `D3` | warmer | warmer |
| `D4` | timer | timer |
| `D5` | **on** | not used, the lamp ignores it |
| `D6` | brighter | brighter |
| `D7` | both lights | 5000 K |
| `D8` | off | off |
| `D9` | darker | darker |
| `DA` | night light | night light |
| `DB` | select | 3000 K |
| `DC` | colder | colder |
| `CD` | not used | **on** |

This table is based on one remote of each model. If yours behaves differently, please [open a lamp
report](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose).

**Pairing:** according to the manual, a lamp is paired by pressing ON on the remote within 5 seconds after it gets power. It
flashes once to confirm. One remote can control any number of lamps, but a lamp only obeys one remote: it remembers its ID.
This also works with a [made-up ID](configuration.md#without-the-original-remote).

**Reception** is rarely perfect. The error correction repairs any two wrong bits, and often more.

**Learn mode** needs a single frame with correct sum and CRC. For remotes that send something else in the same frame
format, it records the codes instead: it collects all frames within 6 bits of each other, takes the majority for each bit,
and needs at least 5 frames on each channel.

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

## CC2500 settings

The chip sends and receives fixed-length packets without its own preamble and CRC. The first four bytes are part of the
data when sending. All register values are in
[`neuhaus_remote.cpp`](../components/neuhaus_remote/neuhaus_remote.cpp).
