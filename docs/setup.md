# Set up

[← Back to the overview](../README.md)

The transmitter is [built](build.md). Now it reads your remote and becomes a light in Home Assistant.

You need:

- a lamp that is already [paired with its original remote](troubleshooting.md#pair-the-lamp-with-its-original-remote)
  and reacts to it. Without the remote, see [Without the original remote](configuration.md#without-the-original-remote)
- [ESPHome](https://esphome.io/guides/getting_started_hassio/) 2026.10 or newer, either as the app in Home Assistant or on
  your computer

There are two steps: first the ESP32 finds out the ID of your remote, then it gets a second configuration for the lamp.

## 1. Read your remote

1. Create a new device in ESPHome with the content of [`learn.yaml`](../examples/learn.yaml). Add the values from
   [`secrets.example.yaml`](../examples/secrets.example.yaml) to your ESPHome secrets and fill in your own.
2. Connect the USB-C port labeled **USB** (not **UART**) and install it. On the command line:
   ```bash
   esphome run learn.yaml
   ```
3. Add the new device to Home Assistant and open its log in ESPHome. It should say `CC2500 ok` and `Learn mode is on`. Lines
   with `RX` are normal, they show everything the radio receives.
4. Hold **ON** of the original remote for **2 seconds**, 1 to 2 m from the antenna. The log now shows your remote:
   ```text
     remotes:
       - id: my_remote
         remote_id: 0x5A
         model: pure_clipse
   ```
   Copy these lines, without the time and `[neuhaus_remote]` in front of them.

The model is a good guess, made from the number of the ON key. If it is wrong or missing, see
[How the model is recognized](configuration.md#how-the-model-is-recognized).

## 2. Set up the lamp

1. Replace the configuration of the device with the content of [`lamp.yaml`](../examples/lamp.yaml).
2. Replace the made-up `remotes:` block with yours.
3. Optional: turn on the commented lines for the upper and lower light, night light and other buttons, if your remote has
   them.
4. Install it again, now also possible over Wi-Fi. Set the light once to 100 % and once to the warmest color, so the lamp
   and Home Assistant agree.

## If something does not work

See [Troubleshooting](troubleshooting.md).
