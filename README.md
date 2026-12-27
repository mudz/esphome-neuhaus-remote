# ESPHome Neuhaus Remote

[![CI](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml/badge.svg)](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![ESPHome](https://img.shields.io/badge/ESPHome-2026.10%2B-black.svg)](https://esphome.io)

Control Neuhaus lamps that only have a 2.4 GHz remote from Home Assistant. An ESP32 with a small radio board learns the
keys of your remote and then sends them itself. You do not have to open the lamp.

![The finished transmitter in its 3D-printed case](docs/images/transmitter.jpg)

- **On/off, brightness and color temperature** as a normal light in Home Assistant
- **Learn mode** for your own remote, no special measuring equipment needed
- **The original remote keeps working**, and Home Assistant follows it
- **Local only**, no cloud and no account

> [!NOTE]
> This is an unofficial project and not connected to Neuhaus.

## How it works

```mermaid
flowchart LR
    HA[Home Assistant] <-- Wi-Fi --> ESP[ESP32-C6]
    ESP <-- SPI --> CC[CC2500 radio]
    CC -- 2.4 GHz --> L[Lamp]
    R[Original remote] -- 2.4 GHz --> L
    R -- 2.4 GHz --> CC
```

## Tested lamps

| Lamp | Article number | Steps | Remote |
|---|---|---|---|
| [Neuhaus PURE Clipse](https://www.paul-neuhaus.de/paul-neuhaus-led-pendelleuchte-pure-clipse-grau-fernbedienung-comfort-lift-memoryfunktion-1/), pendant with upper and lower light | 100.587.18 | 14 | E0040155, keys for the upper and lower light |
| [Neuhaus PURE Popup](https://www.paul-neuhaus.de/paul-neuhaus-pure-popup-led-pendelleuchte-mystic-grey/), pendant | 100.588.40 | 11 | same layout, but keys for 2200, 3000, 4000 and 5000 K |

Both work. Other models may use a different radio. Learn mode only receives, so you can safely find out. Please
[report your result](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose), whether it works or not.

## Hardware

- ESP32-C6-DevKitC-1 (N8)
- CC2500 radio board **S075** with amplifier (PA+LNA) and SMA socket
- 2.4 GHz antenna with SMA plug
- 8 jumper wires, USB-C cable and power supply
- Optional: [3D-printed case](#case)

![Wiring diagram](docs/images/wiring.svg)

<details>
<summary>Wiring as a table</summary>

| S075 | ESP32-C6 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCLK | GPIO20 |
| SI | GPIO21 |
| SO | GPIO22 |
| CSN | GPIO23 |
| PAEN | GPIO18 |
| LNEN | GPIO19 |

</details>

The diagram does not show the real position of the pins, follow the labels on the boards. GDO0 and GDO2 stay free.

> [!WARNING]
> The radio board needs **3.3 V**. Never connect it to 5 V. Screw the antenna on before you power it.

## Getting started

You need [ESPHome](https://esphome.io) 2026.10 or newer, and a lamp that is already paired with its original remote.

### 1. Learn your remote

1. Copy [`learn.yaml`](examples/learn.yaml), and [`secrets.example.yaml`](examples/secrets.example.yaml) as
   `secrets.yaml` with your own values.
2. Connect the USB-C port labeled **USB** (not **UART**), flash the ESP32 and keep the log open:
   ```bash
   esphome run learn.yaml
   ```
3. Hold each key of the original remote for **2 seconds**, 1 to 2 m from the antenna. Wait for the result after each key
   and **note the order**:
   ```text
   KEY_1 learned (26/29/27 frames). Next key.
   KEY_2 learned (18/26/29 frames). Next key.
   ```
4. Add the device to Home Assistant, if you have not yet, and press **Learn finish**. The log now shows your remote as text to copy.

### 2. Set up the lamp

1. Copy [`lamp.yaml`](examples/lamp.yaml) and replace the made-up `remotes:` block with yours.
2. Rename the `KEY_n` lines. The light needs `ON`, `OFF`, `PLUS` and `MINUS`, and for color temperature also `WARMER` and
   `COLDER`. See [key names](docs/configuration.md#key-names).
3. Count the key presses from darkest to brightest and set `steps`.
4. Optional: turn on the commented lines for color keys, night light and other buttons, if your remote has them.
5. Flash it. Set the light once to 100 % and once to the warmest color, so the lamp and Home Assistant agree.

> [!IMPORTANT]
> **Keep your codes private.** The lamps have no protection: anyone in radio range who has the codes can switch them.
> Do not post them in issues.

## Documentation

| Page | Content |
|---|---|
| [Configuration](docs/configuration.md) | All options, key names and actions |
| [Troubleshooting](docs/troubleshooting.md) | Radio not found, nothing learned, wrong brightness |
| [Radio protocol](docs/protocol.md) | How the remote and the lamps work in detail |
| [Wall switch](examples/home-assistant/wall-switch.yaml) | Home Assistant example: smart wall switch and lamp as one light |
| [Changelog](CHANGELOG.md) | What changed |

## Radio protocol

![Recording of one frame and its first 32 bits](docs/images/signal.png)

While a key is held, the remote repeats a 20-byte frame every 21 ms on each of three channels: 2405, 2419 and 2476 MHz.
It uses 2-FSK at 250 kBaud, so a high tone is a 1 and a low tone is a 0.

```text
55 19 90 12 | aa aa aa aa aa aa | kk kk kk kk kk kk kk kk kk kk
fixed         address             key code
```

Each key has a different code on each channel and on each remote. How the codes are calculated is not known, so this
project learns them. [More about the protocol](docs/protocol.md)

## Case

<img src="docs/images/case.png" alt="Case with both boards" width="500">

The [case](hardware/case/case.stl) holds both boards with their jumper wires. It hangs on two screws or lies flat, and was
printed in PLA. The source is [`case.scad`](hardware/case/case.scad) (OpenSCAD).

## Contributing

Reports about other lamps are very welcome, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[MIT](LICENSE)
