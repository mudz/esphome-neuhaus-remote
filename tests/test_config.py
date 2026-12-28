"""Checks that good configurations are accepted and typical mistakes get a clear message.

Runs in the ESPHome container, from the root of the repository:
docker run --rm -v "$PWD":/repo:ro --entrypoint python3 ghcr.io/esphome/esphome:stable /repo/tests/test_config.py
"""

import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
LEARN = (REPO / "examples/learn.yaml").read_text()
LAMP = (REPO / "examples/lamp.yaml").read_text()
VALID = "Configuration is valid"


def without(text, *keys):
    return re.sub(rf'^ +"({"|".join(keys)})": "[0-9A-F]+"\n', "", text, flags=re.M)


PARTS = LAMP.replace(
    '        "COLDER":',
    "".join(f'        "{key}": "{i:060X}"\n' for i, key in enumerate(("UP_LIGHT", "DOWN_LIGHT", "BOTH", "SELECT"), 1))
    + '        "COLDER":',
)
PARTS = PARTS.replace("    steps: 14", '    upper: {name: "Upper"}\n    lower: {name: "Lower"}\n    steps: 14')

# name: (configuration, expected text)
CASES = {
    "learn example": (LEARN, VALID),
    "lamp example": (LAMP, VALID),
    "lamp without color": (without(LAMP, "WARMER", "COLDER"), VALID),
    "unquoted ON and OFF": (LAMP.replace('"ON":', "ON:").replace('"OFF":', "OFF:"), VALID),
    "missing key": (LAMP.replace('"PLUS":', '"KEY_3":'), "needs these keys in remote 'my_remote': PLUS"),
    "WARMER without COLDER": (without(LAMP, "COLDER"), "needs these keys in remote 'my_remote': COLDER"),
    "night_exit without its key": (
        LAMP.replace("    # night_exit: BOTH", "    night_exit: BOTH"),
        "needs these keys in remote 'my_remote': BOTH",
    ),
    "code too short": (re.sub(r'("ON": ")..', r"\1", LAMP), "Expected 60 hex digits"),
    "address too short": (re.sub(r'(address: ")..', r"\1", LAMP), "Expected 12 hex digits"),
    "upper and lower light": (PARTS, VALID),
    "upper light without SELECT": (without(PARTS, "SELECT"), "needs these keys in remote 'my_remote': SELECT"),
    "upper light without lower": (PARTS.replace('    lower: {name: "Lower"}\n', ""), "belong together"),
    "upper light with night_exit": (
        PARTS.replace("    # night_exit: BOTH", "    night_exit: BOTH"),
        "cannot be used together",
    ),
    "cold and warm swapped": (LAMP.replace("2200 K", "7000 K"), "must be colder"),
}


def check(item):
    name, (config, expected) = item
    with tempfile.TemporaryDirectory() as folder:
        config, count = re.subn(r"github://mudz/esphome-neuhaus-remote@\S+", str(REPO / "components"), config)
        assert count == 1, "external_components source not found"
        Path(folder, "test.yaml").write_text(config)
        shutil.copy(REPO / "examples/secrets.example.yaml", Path(folder, "secrets.yaml"))
        result = subprocess.run(["esphome", "config", "test.yaml"], cwd=folder, capture_output=True, text=True)
    output = re.sub(r"\x1b\[[0-9;]*m", "", result.stdout + result.stderr)
    ok = expected in " ".join(output.split()) and (result.returncode == 0) == (expected == VALID)
    print("ok    " if ok else "FAILED", name, "" if ok else "\n" + output[-1500:])
    return ok


if __name__ == "__main__":
    with ThreadPoolExecutor(max_workers=3) as pool:
        sys.exit(not all(list(pool.map(check, CASES.items()))))
