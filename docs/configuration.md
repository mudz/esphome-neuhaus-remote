# Configuration

[← Back to the overview](../README.md)

Complete examples: [`learn.yaml`](../examples/learn.yaml) and [`lamp.yaml`](../examples/lamp.yaml).

## Component

```yaml
external_components:
  - source: github://mudz/esphome-neuhaus-remote@v2.0.0
    components: [neuhaus_remote]

spi:
  interface: software
  clk_pin: GPIO20
  mosi_pin: GPIO21
  miso_pin: GPIO22

neuhaus_remote:
  cs_pin: GPIO23
  pa_en_pin: GPIO18
  lna_en_pin: GPIO19
  remotes:
    - id: my_remote
      remote_id: 0x5A  # from learn mode
      model: pure_clipse
```

| Option | Default | Description |
|---|---|---|
| `cs_pin` | required | Chip select of the CC2500 (CSN) |
| `pa_en_pin` | required | Switches the amplifier for sending (PAEN) |
| `lna_en_pin` | required | Switches the amplifier for receiving (LNEN) |
| `tx_power` | `0xC6` | Power value of the CC2500 (PATABLE), before the amplifier of the board. `0xC6` is -12 dBm. Stay within the radio rules of your country |
| `remotes` | empty | Your remotes, see below. Without any, learn mode starts by itself |

### `remotes`

| Option | Description |
|---|---|
| `id` | Required, name for the light and the actions |
| `remote_id` | ID of the remote from learn mode, `0x00` to `0xFF` |
| `model` | Lamp from the library: `pure_clipse` or `pure_popup`. Sets the keys, and the defaults for `steps`, `color_keys` and `night_exit` of the light |
| `keys` | Your own keys, as `NAME: number`. Together with `model` they are added or replace the ones of the library |
| `address` | Instead of `remote_id`, for recorded codes: 12 hex digits. `keys` then has 60 hex digits per key |
| `on_key` | Automation when the original remote is used, `x` is the key name. Presses of the same key less than 0.6 s apart count as one |

One transmitter can control several lamps: add one entry per remote.

### How the model is recognized

Learn mode compares the number of the **ON** key with the library: `0xD5` is shown as `pure_clipse`, `0xCD` as `pure_popup`.
The lamp itself sends nothing, so this is only a good guess. Other lamps may come with the same remote, and so far only one
remote of each model was available.

- **The wrong model is shown:** write the right one after `model:`, or use your own keys as described below.
- **The lamp works, but the brightness is wrong:** set `steps` in the light.
- **Your lamp is in the library, but its ON number is unknown:** set `model` and only change ON:

  ```yaml
    remotes:
      - id: my_remote
        remote_id: 0x5A
        model: pure_clipse
        keys:
          "ON": 0xCD  # printed by learn mode
  ```

Please [report](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose) all three cases, so the library gets better.

### Lamps that are not in the library

If learn mode does not know your lamp, press the other keys as well and note the order. It then prints numbers:

```yaml
  remotes:
    - id: my_remote
      remote_id: 0x5A
      keys:
        "ON": 0xD5   # was KEY_1
        "OFF": 0xD8  # was KEY_2
```

Give the keys their names and set `steps` in the light: dim the lamp to its darkest with the original remote, then count
the short presses until it no longer gets brighter. Then please
[add your lamp to the library](../CONTRIBUTING.md#add-your-lamp-to-the-library).

If learn mode says that the remote is of an unknown kind, it records the codes instead. Hold each key for 2 seconds, wait for
the result, press **Learn finish** on the device page at the end, and use the printed `address` and `keys` in the same way.
Configurations from version 1 look like this and keep working.

### Without the original remote

The transmitter can also be the remote itself, for example if the original is lost. The lamp then **no longer obeys the
original remote**, until you [pair that again](troubleshooting.md#pair-the-lamp-with-its-original-remote).

1. Choose any `remote_id` and set the `model` of your lamp.
2. Turn on the button `Pair lamp` in [`lamp.yaml`](../examples/lamp.yaml) and install it.
3. Switch the lamp on at the wall switch and press the button in Home Assistant within 5 seconds, but not in the first
   second.

This was tested with a PURE Popup. If a neighbor has such a lamp, make sure that yours does not react to their remote, and
choose another ID if it does.

### Key names

The light uses these names. All others are free, up to 24 letters, digits and `_`.

| Name | Key | Note |
|---|---|---|
| `ON`, `OFF` | power | required |
| `PLUS`, `MINUS` | brighter, darker | required |
| `WARMER`, `COLDER` | color temperature | both or none |
| `UP_LIGHT`, `DOWN_LIGHT`, `BOTH`, `SELECT` | upper light, lower light, both, choose which one to dim | only for a lamp with [upper and lower light](#upper-and-lower-light) |
| `NIGHT` | night light | optional, the light then shows lowest brightness and warmest color |

## Light

```yaml
light:
  - platform: neuhaus_remote
    name: "Lamp"
    remote: my_remote
```

| Option | Default | Description |
|---|---|---|
| `remote` | required | `id` of the remote |
| `steps` | from the model | Number of steps from darkest to brightest. The same number is used for color |
| `cold_white_color_temperature` | `5000 K` | Coldest color |
| `warm_white_color_temperature` | `2200 K` | Warmest color |
| `color_keys` | from the model | Keys that jump to a fixed color, for example `K3000: 3000 K`. Used where they are faster than steps |
| `night_exit` | from the model | Key that brings the normal light back after `NIGHT` |
| `upper`, `lower` | none | Two more lights, see [below](#upper-and-lower-light) |

All options of the [ESPHome light](https://esphome.io/components/light/) work too. Transitions have no effect, because the lamp
moves in steps of its own.

### Upper and lower light

Some lamps, like the PURE Clipse, have an upper and a lower light. With `upper` and `lower` you get three lights in Home
Assistant: the whole lamp and one for each part, each with its own brightness and color.

```yaml
light:
  - platform: neuhaus_remote
    name: "Lamp"
    remote: my_remote
    upper:
      name: "Upper light"
    lower:
      name: "Lower light"
```

- All of these keys are needed: `ON`, `OFF`, `PLUS`, `MINUS`, `WARMER`, `COLDER`, `UP_LIGHT`, `DOWN_LIGHT`, `BOTH` and
  `SELECT`.
- Turning on the whole lamp turns on both parts. Its brightness and color go to the parts that are on, and it shows
  their average.
- While both parts are on, the lamp only changes one of them after `SELECT`. It blinks once for the lower and twice for
  the upper light. That is why a change starts about half a second after you let go of the slider.
- `night_exit` and `color_keys` cannot be used here. After `NIGHT`, `BOTH` is sent automatically.
- After the first installation, set the whole lamp to 50 %, then to 100 %, and once to the warmest color.

`upper` and `lower` accept all options of the [ESPHome light](https://esphome.io/components/light/), for example
`restore_mode`. One more option belongs to the lamp itself:

| Option | Default | Description |
|---|---|---|
| `select_timeout` | `2s` | How long after the last step the choice made with `SELECT` is still used. Must be shorter than the time after which your lamp forgets it |

## Actions

```yaml
on_press:
  - neuhaus_remote.press:
      id: my_remote
      key: TIMER
      hold: 300ms
```

| Action | Description |
|---|---|
| `neuhaus_remote.press` | Sends a key. `hold` is 300 ms by default and 2 s at most. The light counts it as **one** step, so use 200 ms for `PLUS`, `MINUS`, `WARMER` and `COLDER` |
| `neuhaus_remote.learn_start` | Starts learn mode. Until it ends, the original remote is not followed |
| `neuhaus_remote.learn_finish` | Prints the remote in the log again and ends learn mode |
