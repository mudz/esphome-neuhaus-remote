# Troubleshooting

[← Back to the overview](../README.md)

## "CC2500 not found" in the log

The ESP32 cannot talk to the radio board. Check the wires, above all `SI` and `SO`, and that `VCC` is on 3.3 V. If only
some registers are wrong, a wire is loose or too long.

## Learn mode shows nothing

- Hold the key for 2 seconds, 1 to 2 m from the antenna.
- Check that the antenna is screwed on and the remote has good batteries.
- Set the logger to `DEBUG`. Every line with `RX` is something the radio received. A few random lines per second are
  normal noise. While you hold a key, many similar lines should appear.

If there are none, your remote probably uses a different radio. Please
[report it](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose), with the type printed on the remote.

## "Not enough received"

This comes when something repeats that is not a readable frame, usually because of a weak signal. Hold the key longer or
move closer. The three numbers are the frames received per channel, each needs at least 5.

## The lamp does not react

- Does it react to the original remote? If not, it has no power or is no longer paired, see the next section.
- Was the remote replaced or paired again? Then read its ID again.
- Is the `model` right? The lamps use different numbers for ON.
- Move the transmitter closer. A metal cabinet or a Wi-Fi access point next to it can be enough to block it.

## Pair the lamp with its original remote

According to the manual of the lamp:

1. Switch the lamp on at the wall switch.
2. Press **ON** on the remote within 5 seconds. The lamp flashes once when it worked.

One remote can control any number of lamps, but a lamp can only be operated by one remote. The transmitter copies your
remote, so it does not have to be paired and the remote keeps working.

**Several lamps with different remotes:** do not send ON for one lamp in the first 5 seconds after another one gets power.
The other lamp could take it as pairing with the wrong remote. This has not been tested. If it happens, pair the lamp again
as above.

## Brightness or color in Home Assistant is wrong

The lamp reports nothing, so the light can only count the steps it sent or heard. It loses count when it misses the
original remote. Set the brightness to 1 % or 100 %, and the color to one end. If Home Assistant already shows that
value, set it again: the whole range is then sent once more.

If it is always wrong, count the steps of your lamp again and correct `steps`.

## Dimming is slow

Each step is a key press of 200 ms. The whole range of 14 steps takes about 3 seconds, as with the original remote.

## The lamp is on, but Home Assistant shows off

Without power the lamp keeps its brightness and color, and it is always on when the power returns. If a wall switch cuts
the power, the [wall switch example](../examples/home-assistant/wall-switch.yaml) keeps both in step, if the switch is a
relay in Home Assistant.
