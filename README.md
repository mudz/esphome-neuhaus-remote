# ESPHome remote for Neuhaus 2.4 GHz lamps

![The finished transmitter in its printed case](docs/transmitter.jpg)

Control a Neuhaus lamp that only has a 2.4 GHz remote from Home Assistant: on/off, brightness and color temperature.
An ESP32 with a small radio board learns the keys of **your** remote and then sends them itself. The lamp is not opened,
and the original remote keeps working. If you use it, the light in Home Assistant follows.

> **Unofficial project, not connected to Neuhaus.** Tested with two remotes and their two lamps only: a PURE Clipse
> pendant (remote type E0040155) and a chandelier with a similar remote that has fixed color keys. Other models may
> use a different radio. Learn mode only receives, so you can find out before you send anything.

## Parts

- ESP32-C6-DevKitC-1 (N8)
- CC2500 radio board **S075** with amplifier (PA+LNA) and SMA socket, plus a 2.4 GHz antenna
- 8 jumper wires, USB-C cable and power supply
- Optional: 3D-printed [case](case/)

## Wiring

**The radio board needs 3.3 V. Never connect it to 5 V.** Screw the antenna on before you power it.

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

GDO0 and GDO2 stay free.

## Step 1: learn your remote

The lamp must already be paired with its original remote and react to it. The ESP32 copies that remote, so it needs no
pairing of its own. If you ever change the remote, learn the new one again.

1. Copy [`examples/1-learn.yaml`](examples/1-learn.yaml), and [`secrets.example.yaml`](examples/secrets.example.yaml)
   as `secrets.yaml` with your own values.
2. Flash it over USB and keep the log open: `esphome run 1-learn.yaml`
3. Hold each key of the original remote for **2 seconds**, 1 to 2 m from the antenna. Wait for the result in the log and
   **note the order**:
   ```
   KEY_1 learned (17/17/17 frames). Next key.
   KEY_2 learned (7/12/13 frames). Next key.
   ```
4. Press **Learn finish** in Home Assistant. The log shows your remote as text to copy.

Nothing learned at all? Then your remote probably uses a different radio.

## Step 2: use the lamp

1. Copy [`examples/2-lamp.yaml`](examples/2-lamp.yaml) and replace the made-up `remotes:` block with yours.
2. Rename the `KEY_n` lines. The light needs `ON`, `OFF`, `PLUS` and `MINUS`. For color temperature it also needs
   `WARMER` and `COLDER`, and `NIGHT` is understood too. All other names are free.
3. Count the key presses from darkest to brightest and set `steps`.
4. Flash it. Move the light once to 100 % and once to the warmest color, so lamp and Home Assistant agree.

**Keep your codes private.** The lamps have no protection: anyone in radio range who has the codes can switch them.
Do not post them in issues.

## Options

### `neuhaus_remote:`

| Option | |
|---|---|
| `cs_pin`, `pa_en_pin`, `lna_en_pin` | Required, see wiring |
| `tx_power` | CC2500 power value before the board's amplifier, default `0xC6` (-12 dBm). Stay within the radio rules of your country |
| `remotes` | List of learned remotes: `id`, `address`, `keys`, and `on_key` (automation when the original remote is used, `x` is the key name) |

### `light:` with `platform: neuhaus_remote`

| Option | |
|---|---|
| `remote` | Required, `id` of the remote |
| `steps` | Required, number of steps from darkest to brightest. The same number is used for color |
| `cold_white_color_temperature`, `warm_white_color_temperature` | Both ends of the color range, default 6500 K and 2700 K |
| `color_keys` | Keys for fixed colors, for example `K3000: 3000 K` |
| `night_exit` | Key that brings the normal light back after `NIGHT` |

### Actions

- `neuhaus_remote.press`: `id`, `key` and `hold` (default 300 ms). One brightness step is 200 ms.
- `neuhaus_remote.learn_start` and `neuhaus_remote.learn_finish`

## Good to know

- **The lamp reports nothing.** Home Assistant shows what was sent or heard. If they no longer match, set the light to
  1 % or 100 % once.
- **Dimming takes a moment:** each step is a key press, the whole range takes about 3 seconds.
- **Wall switch:** without power the lamp cannot receive anything.
  [`home-assistant-wall-switch.yaml`](examples/home-assistant-wall-switch.yaml) combines a smart wall switch and the
  lamp into one light.

## Radio protocol

![Recording of one frame and its first 32 bits](docs/signal.png)

| | |
|---|---|
| Channels | 2405, 2419 and 2476 MHz |
| Modulation | 2-FSK, 250 kBaud: a high tone is 1, a low tone is 0 |
| Frame | 20 bytes, repeated every 21 ms on each channel while a key is held |
| Security | none: fixed codes, no counter |

```
55 19 90 12 | aa aa aa aa aa aa | kk kk kk kk kk kk kk kk kk kk
fixed         address             key code
```

Each key has a different code on each of the three channels, and other codes on another remote. How they are calculated is
not known, so this project learns them. More details, including pairing and the radio settings:
[docs/protocol.md](docs/protocol.md)

## Case

![Case with both boards](case/case.png)

[`case.stl`](case/case.stl) for both boards with jumper wires, printed in PLA. It hangs on two screws or lies flat. The
source is [`case.scad`](case/case.scad) (OpenSCAD).

## License

[MIT](LICENSE)
