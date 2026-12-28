# Configuration

Complete examples: [`learn.yaml`](../examples/learn.yaml) and [`lamp.yaml`](../examples/lamp.yaml).

## Component

```yaml
external_components:
  - source: github://mudz/esphome-neuhaus-remote@v1.1.0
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
      address: "..."  # from learn mode
      keys:
        "ON": "..."
        "OFF": "..."
```

| Option | Default | Description |
|---|---|---|
| `cs_pin` | required | Chip select of the CC2500 (CSN) |
| `pa_en_pin` | required | Switches the amplifier for sending (PAEN) |
| `lna_en_pin` | required | Switches the amplifier for receiving (LNEN) |
| `tx_power` | `0xC6` | Power value of the CC2500 (PATABLE), before the amplifier of the board. `0xC6` is -12 dBm. Stay within the radio rules of your country |
| `remotes` | empty | Learned remotes, see below. Without any, learn mode starts by itself |

### `remotes`

| Option | Description |
|---|---|
| `id` | Required, name for the light and the actions |
| `address` | Required, 12 hex digits from learn mode |
| `keys` | Required, one line per key: name and 60 hex digits from learn mode |
| `on_key` | Automation when the original remote is used, `x` is the key name. Presses of the same key less than 0.6 s apart count as one |

One transmitter can control several lamps: add one entry per remote.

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
    steps: 14
```

| Option | Default | Description |
|---|---|---|
| `remote` | required | `id` of the remote |
| `steps` | required | Number of steps from darkest to brightest. The same number is used for color |
| `cold_white_color_temperature` | `5000 K` | Coldest color |
| `warm_white_color_temperature` | `2200 K` | Warmest color |
| `color_keys` | empty | Keys that jump to a fixed color, for example `K3000: 3000 K`. Used where they are faster than steps |
| `night_exit` | none | Key that brings the normal light back after `NIGHT` |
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
    steps: 14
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
| `neuhaus_remote.learn_finish` | Prints the learned remote in the log and ends learn mode |
