<img src="docs/images/banner.jpg" alt="Neuhaus lamps in Home Assistant. The finished transmitter in its 3D-printed case">

# ESPHome Neuhaus Remote

[![CI](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml/badge.svg)](https://github.com/mudz/esphome-neuhaus-remote/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/mudz/esphome-neuhaus-remote)](https://github.com/mudz/esphome-neuhaus-remote/releases/latest)
[![ESPHome](https://img.shields.io/badge/ESPHome-2026.10%2B-black.svg)](https://esphome.io)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**[Supported lamps](#supported-lamps)** · **[Build](docs/build.md)** · **[Set up](docs/setup.md)** ·
**[Configuration](docs/configuration.md)** · **[Troubleshooting](docs/troubleshooting.md)** ·
**[How the codes work](docs/protocol.md)**

Some Neuhaus lamps can only be controlled with their 2.4 GHz remote. This project brings them into Home Assistant: an
ESP32 with a small radio board reads the ID of your remote from one key press and then sends all its keys itself.

- **A normal light** with on/off, brightness and color temperature
- **Upper and lower light separately**, for lamps that have both
- **Set up with one key press** on the original remote
- **The original remote keeps working**, and Home Assistant follows it
- **Nothing to open or solder in the lamp**
- **Local only**, no cloud and no account

```mermaid
flowchart LR
    HA[Home Assistant] <-- Wi-Fi --> T[Transmitter<br>ESP32-C6 + CC2500]
    T -- 2.4 GHz --> L[Lamp]
    R[Original remote] -- 2.4 GHz --> L
    R -. listens .-> T
```

## Supported lamps

| Lamp | Article number | `model` | Brightness steps | Special keys |
|---|---|---|---|---|
| Neuhaus PURE Clipse | 100.587.xx | `pure_clipse` | 14 | upper light, lower light, both |
| Neuhaus PURE Popup | 100.588.xx | `pure_popup` | 11 | 2200, 3000, 4000 and 5000 K |

Both are pendants and were tested with one lamp each. `xx` stands for the color.

**Another lamp?** Reading a remote only receives, so you can safely try it. Please [report the
result](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose), whether it works or not, or [add the lamp to the
library](CONTRIBUTING.md#add-your-lamp-to-the-library).

## Quick start

1. **[Build the transmitter](docs/build.md)** from an ESP32-C6, a CC2500 radio board, an antenna and 8 wires. There is a
   3D-printed case for it.
2. **[Read your remote](docs/setup.md#1-read-your-remote):** install [`learn.yaml`](examples/learn.yaml) and hold **ON** for
   2 seconds. The log shows the ID and the model.
3. **[Set up the lamp](docs/setup.md#2-set-up-the-lamp):** put both into [`lamp.yaml`](examples/lamp.yaml) and install it:

   ```yaml
   neuhaus_remote:
     # ...
     remotes:
       - id: my_remote
         remote_id: 0x5A      # from the log
         model: pure_clipse   # from the log

   light:
     - platform: neuhaus_remote
       name: "Lamp"
       remote: my_remote
   ```

> [!IMPORTANT]
> **The lamps have no protection.** There are only 256 remote IDs, so anyone in radio range with the right hardware can
> switch such a lamp, with or without this project. Do not use one where that would be a problem, and do not post your
> `remote_id` or recorded codes in issues.

## Documentation

| Page | Content |
|---|---|
| [Build the transmitter](docs/build.md) | Parts, wiring, case |
| [Set up](docs/setup.md) | From the first installation to the light in Home Assistant |
| [Configuration](docs/configuration.md) | All options, new lamps, replacing a lost remote |
| [Troubleshooting](docs/troubleshooting.md) | Radio not found, lamp does not react, wrong brightness |
| [How the codes work](docs/protocol.md) | What the remote sends, explained simply and in detail |
| [Wall switch](examples/home-assistant/wall-switch.yaml) | Example: smart wall switch and lamp as one light |
| [Changelog](CHANGELOG.md) | What changed in each version |

## Help and contributing

Questions, problems and reports about other lamps are welcome as an
[issue](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose). How to add a lamp or change the code is
described in [CONTRIBUTING.md](CONTRIBUTING.md).

## Thanks

To [ESP-SDR](https://github.com/ESPARGOS/esp-sdr) by ESPARGOS, which turns an ESP32 into a simple software defined radio.
The recordings used to work out the codes were made with it. It is not needed to use this project.

## License

[MIT](LICENSE). This is an unofficial project and not connected to Neuhaus.
