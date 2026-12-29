# Changelog

## 2.0.0 - 2026-12-29

- The code of the remotes is solved: all keys are [calculated](docs/protocol.md#in-short) from the ID of the remote
- Setup with one press of ON instead of holding every key. The configuration only needs `remote_id` and `model`
- Library of lamps with key numbers, steps and colors: PURE Clipse and PURE Popup.
  [Add yours](CONTRIBUTING.md#add-your-lamp-to-the-library)
- The transmitter can [replace a lost remote](docs/configuration.md#without-the-original-remote)
- Bit errors are repaired in learn mode
- Recorded codes from version 1 keep working without changes

## 1.1.0 - 2026-12-28

- Lamps with an upper and a lower light: one light entity for each, with its own on/off, brightness and color
  ([configuration](docs/configuration.md#upper-and-lower-light)). Tested with a PURE Clipse
- Existing configurations work without changes

## 1.0.0 - 2026-12-27

First version.

- Learn mode for Neuhaus 2.4 GHz remotes
- Light with brightness, color temperature, color keys and night light
- Follows the original remote
- Example configurations, case and protocol description
