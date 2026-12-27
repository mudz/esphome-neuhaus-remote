# Contributing

## Report a lamp

The most helpful contribution: tell us whether it works with your lamp. Use the
[lamp report form](https://github.com/mudz/esphome-neuhaus-remote/issues/new/choose).

**Never post the address or key codes of your remote.** Anyone near your home could switch your lamps with them.

## Change the code

| Folder | Content |
|---|---|
| `components/neuhaus_remote/` | The ESPHome component: `neuhaus_remote` is the radio, `learner` the learn mode, `neuhaus_light` the light |
| `tests/` | Tests that run without hardware |
| `examples/` | Configurations, also compiled by the automatic checks |
| `hardware/case/` | 3D-printed case |

Run the tests before you open a pull request:

```bash
# Learn mode and light, with a normal C++ compiler
g++ -std=c++17 -o /tmp/test_learner tests/test_learner.cpp && /tmp/test_learner
g++ -std=c++17 -Itests/mocks -o /tmp/test_light tests/test_light.cpp components/neuhaus_remote/neuhaus_light.cpp && /tmp/test_light

# Good and bad configurations, with Docker
docker run --rm -v "$PWD":/repo:ro --entrypoint python3 ghcr.io/esphome/esphome:stable /repo/tests/test_config.py
```

Format C++ with `clang-format` and Python with `ruff format`. If you changed something that is sent by radio, please say in
the pull request which lamp you tried it with.
