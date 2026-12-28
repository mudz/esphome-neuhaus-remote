# ESPHome Neuhaus Remote

[![CI](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml/badge.svg)](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![ESPHome](https://img.shields.io/badge/ESPHome-2026.10%2B-black.svg)](https://esphome.io)

Control Neuhaus lamps that only have a 2.4 GHz remote from Home Assistant. An ESP32 with a small radio board learns the
keys of your remote and then sends them itself. You do not have to open the lamp.

![The finished transmitter in its 3D-printed case](docs/images/transmitter.jpg)

- **On/off, brightness and color temperature** as a normal light in Home Assistant
- **Upper and lower light separately**, for lamps that have both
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
| Neuhaus PURE Clipse, pendant with upper and lower light | 100.587.xx | 14 | E0040155, keys for the upper and lower light |
| Neuhaus PURE Popup, pendant | 100.588.xx | 11 | same layout, but keys for 2200, 3000, 4000 and 5000 K |

Both work. `xx` stands for the color of the lamp, tested in mystic grey. Other models may use a different radio. Learn
mode only receives, so you can safely find out. Please [report your
result](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose), whether it works or not.

## Hardware

- ESP32-C6-DevKitC-1 (N8)
- CC2500 radio board **S075** with amplifier (PA+LNA) and SMA socket. If it comes without pins, you have to solder them on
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

The diagram does not show the real position of the pins. This is the pin header of the tested S075, seen with the chips
facing up and the antenna socket on the right:

```text
 VCC  ● ● VCC
 SCLK ● ● SI
 SO   ● ● CSN
 PAEN ● ● GDO2     ──▶ antenna
 LNEN ● ● GDO0
 GND  ● ● GND
```

One VCC and one GND are enough, GDO0 and GDO2 stay free. If the labels on your board are different, follow the labels.

> [!WARNING]
> The radio board needs **3.3 V**. Never connect it to 5 V. Screw the antenna on before you power it.

## Getting started

You need:

- a lamp that is already [paired with its original remote](docs/troubleshooting.md#pair-the-lamp-with-its-original-remote)
  and reacts to it
- [ESPHome](https://esphome.io/guides/getting_started_hassio/) 2026.10 or newer, either as the app in Home Assistant or on
  your computer

There are two steps: first the ESP32 learns your remote, then it gets a second configuration for the lamp.

### 1. Learn your remote

1. Create a new device in ESPHome with the content of [`learn.yaml`](examples/learn.yaml). Add the values from
   [`secrets.example.yaml`](examples/secrets.example.yaml) to your ESPHome secrets and fill in your own.
2. Connect the USB-C port labeled **USB** (not **UART**) and install it. On the command line:
   ```bash
   esphome run learn.yaml
   ```
3. Add the new device to Home Assistant and open its log in ESPHome. It should say `CC2500 ok` and `Learn mode is on`. Lines
   with `RX` are normal, they show everything the radio receives.
4. Hold each key of the original remote for **2 seconds**, 1 to 2 m from the antenna. Wait for the result before the next
   key, and **write down the order**, for example: 1 on, 2 off, 3 brighter, 4 darker, 5 warmer, 6 colder.
   ```text
   KEY_1 learned (26/29/27 frames). Next key.
   KEY_2 learned (18/26/29 frames). Next key.
   ```
   The lamp reacts too, that is normal.
5. Press **Learn finish** on the device page in Home Assistant. The log now shows your remote:
   ```text
     remotes:
       - id: my_remote
         address: "0123456789AB"
         keys:
           "KEY_1": "38B4E652E44D..."
           "KEY_2": "2B902F8911E8..."
   ```
   Copy these lines, without the time and `[neuhaus_remote]` in front of them. They are lost when the ESP32 restarts.

### 2. Set up the lamp

1. Replace the configuration of the device with the content of [`lamp.yaml`](examples/lamp.yaml).
2. Replace the made-up `remotes:` block with yours, and give the keys their names in the order you wrote down:
   ```yaml
   neuhaus_remote:
     # the lines with the pins stay as they are
     remotes:
       - id: my_remote
         address: "0123456789AB"
         keys:
           "ON": "38B4E652E44D..."   # was KEY_1
           "OFF": "2B902F8911E8..."  # was KEY_2
   ```
   The light needs `ON`, `OFF`, `PLUS` (brighter) and `MINUS` (darker), and for color temperature also `WARMER` and
   `COLDER`. See [key names](docs/configuration.md#key-names) for the others.
3. Set `steps`: dim the lamp to its darkest with the original remote, then count the short presses until it no longer gets
   brighter.
4. Optional: turn on the commented lines for the upper and lower light, color keys, night light and other buttons, if
   your remote has them.
5. Install it again, now also possible over Wi-Fi. Set the light once to 100 % and once to the warmest color, so the lamp
   and Home Assistant agree.

If something does not work, see [Troubleshooting](docs/troubleshooting.md).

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

![Animation: both boards go into the case, then the jumper wires, the lid, the antenna and the USB cable](docs/images/assembly.gif)

The [case](hardware/case/case.stl) holds both boards with their jumper wires, and was printed in PLA. To assemble it:

1. Put both boards in with the chips facing **down**, so the pins point up to the lid.
2. The USB port labeled **USB** goes to the opening, the antenna socket through the round hole.
3. Connect the 8 jumper wires as shown in the [wiring diagram](#hardware). With the chips facing down, the pin header is
   mirrored: VCC is on the side of the ESP32.
4. Press the lid on until it snaps in, then screw on the antenna and connect the USB cable.

It lies flat or hangs on two screws. The source is [`case.scad`](hardware/case/case.scad) (OpenSCAD).

## Contributing

Reports about other lamps are very welcome, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Thanks

To [ESP-SDR](https://github.com/ESPARGOS/esp-sdr) by ESPARGOS, which turns an ESP32 into a simple software defined radio.
The recordings used to work out the [radio protocol](docs/protocol.md) were made with it. It is not needed to use this
project.

## License

[MIT](LICENSE)
