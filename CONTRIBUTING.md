# Contributing

## Report a lamp

The most helpful contribution: tell us whether it works with your lamp. Use the
[lamp report form](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose).

**Never post the `remote_id`, address or key codes of your remote.** Anyone near your home could switch your lamps with them.
Key numbers like `0xD5` are fine, they are the same for all lamps of a model.

## Add your lamp to the library

[`models.py`](components/neuhaus_remote/models.py) is the library of known lamps. If yours is not in it, learn mode prints
the number of each key you press. Add an entry with the name of your lamp:

```python
    # Neuhaus <name>, <article number>, remote <type>
    "pure_example": {
        "keys": {**COMMON_KEYS, "ON": 0xD5, "K3000": 0xDB},
        "steps": 14,
        "color_keys": {"K3000": "3000 K"},
    },
```

- `COMMON_KEYS` are the keys that had the same number on all remotes so far. Check them with your remote.
- [Key names](docs/configuration.md#key-names) with a meaning for the light must be the same as there.
- `steps` is the number of short presses from darkest to brightest.
- Add the lamp to the table in the [README](README.md#supported-lamps) as well.

If you prefer not to change code, put the key numbers in a lamp report and we add it.

## Change the code

| Folder | Content |
|---|---|
| `components/neuhaus_remote/` | The ESPHome component: `models.py` is the library of lamps, `codec` calculates and reads the codes, `neuhaus_remote` is the radio, `learner` records unknown remotes, `neuhaus_light` and `neuhaus_dual_light` are the lights |
| `tests/` | Tests that run without hardware |
| `examples/` | Configurations, also compiled by the automatic checks |
| `hardware/case/` | 3D-printed case |

Run the tests before you open a pull request:

```bash
# Codes, learn mode and lights, with a normal C++ compiler
g++ -std=c++17 -O2 -o /tmp/test_codec tests/test_codec.cpp && /tmp/test_codec
g++ -std=c++17 -o /tmp/test_learner tests/test_learner.cpp && /tmp/test_learner
g++ -std=c++17 -Itests/mocks -o /tmp/test_light tests/test_light.cpp components/neuhaus_remote/neuhaus_light.cpp && /tmp/test_light
g++ -std=c++17 -Itests/mocks -o /tmp/test_dual_light tests/test_dual_light.cpp components/neuhaus_remote/neuhaus_dual_light.cpp && /tmp/test_dual_light

# Good and bad configurations, with Docker
docker run --rm -v "$PWD":/repo:ro --entrypoint python3 ghcr.io/esphome/esphome:stable /repo/tests/test_config.py
```

Format C++ with `clang-format` and Python with `ruff format`. If you changed something that is sent by radio, please say in
the pull request which lamp you tried it with.
