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
MODEL = "      remote_id: 0x5A\n      model: pure_clipse  # or pure_popup\n"
assert MODEL in LAMP
REMOTE = "    remote: my_remote\n"
# The same lamp with recorded codes (made up), as in version 1
CODES = LAMP.replace(
    MODEL,
    """      address: "0123456789AB"
      keys:
        "ON": "38B4E652E44DA7F2370D9E260E27136550A4A3A6D07F5C0C332F8B123FD2"
        "OFF": "2B902F8911E81818F8C99D5D5D9831957504D90E945DE2E8F54EE781F636"
        "PLUS": "D85099095AA300165A67036F9B540D6B8F0BE21124179C3DD9F73817118D"
        "MINUS": "264AAD6CB6DD210FAF94ACD3CF92C190237CB11F5D108CF25930263970A1"
        "WARMER": "B5769FA0F1483F95A90D9DF2F130D60FCF04BD93F50AE69514DA8C65B10C"
        "COLDER": "CCDAEBF990D19838B0D7EC0B3E97818ECB96C4DBADBE172296D5234A4C6B"
""",
).replace(REMOTE, REMOTE + "    steps: 14\n")
UPPER_LOWER = REMOTE + '    upper: {name: "Upper"}\n    lower: {name: "Lower"}\n'
NUMBERS = LAMP.replace(
    MODEL,
    """      remote_id: 0x5A
      keys: {ON: 0xCD, OFF: 0xD8, PLUS: 0xD6, MINUS: 0xD9}
""",
)


def without(text, *keys):
    return re.sub(rf'^ +"({"|".join(keys)})": "[0-9A-F]+"\n', "", text, flags=re.M)


PARTS = CODES.replace(
    '        "COLDER":',
    "".join(f'        "{key}": "{i:060X}"\n' for i, key in enumerate(("UP_LIGHT", "DOWN_LIGHT", "BOTH", "SELECT"), 1))
    + '        "COLDER":',
)
PARTS = PARTS.replace("    steps: 14", '    upper: {name: "Upper"}\n    lower: {name: "Lower"}\n    steps: 14')

# name: (configuration, expected text)
CASES = {
    "learn example": (LEARN, VALID),
    "lamp example": (LAMP, VALID),
    "lamp without color": (without(CODES, "WARMER", "COLDER"), VALID),
    "recorded codes": (CODES, VALID),
    "unquoted ON and OFF": (CODES.replace('"ON":', "ON:").replace('"OFF":', "OFF:"), VALID),
    "missing key": (CODES.replace('"PLUS":', '"KEY_3":'), "needs these keys in remote 'my_remote': PLUS"),
    "WARMER without COLDER": (without(CODES, "COLDER"), "needs these keys in remote 'my_remote': COLDER"),
    "night_exit without its key": (
        CODES.replace("    steps: 14", "    steps: 14\n    night_exit: BOTH"),
        "needs these keys in remote 'my_remote': BOTH",
    ),
    "code too short": (re.sub(r'("ON": ")..', r"\1", CODES), "Expected 60 hex digits"),
    "address too short": (re.sub(r'(address: ")..', r"\1", CODES), "Expected 12 hex digits"),
    "upper and lower light": (PARTS, VALID),
    "upper light without SELECT": (without(PARTS, "SELECT"), "needs these keys in remote 'my_remote': SELECT"),
    "upper light without lower": (PARTS.replace('    lower: {name: "Lower"}\n', ""), "belong together"),
    "upper light with night_exit": (
        PARTS.replace("    steps: 14", "    steps: 14\n    night_exit: BOTH"),
        "cannot be used together",
    ),
    "cold and warm swapped": (CODES.replace("2200 K", "7000 K"), "must be colder"),
    "model pure_popup": (LAMP.replace("model: pure_clipse", "model: pure_popup"), VALID),
    "model with upper and lower light": (LAMP.replace(REMOTE, UPPER_LOWER), VALID),
    "model without upper light": (
        LAMP.replace(REMOTE, UPPER_LOWER).replace("model: pure_clipse", "model: pure_popup"),
        "needs these keys in remote 'my_remote': BOTH, DOWN_LIGHT, SELECT, UP_LIGHT",
    ),
    "unknown model": (LAMP.replace("model: pure_clipse", "model: pure_x"), "Unknown value 'pure_x'"),
    "own key numbers": (NUMBERS.replace(REMOTE, REMOTE + "    steps: 14\n"), VALID),
    "own key numbers without steps": (NUMBERS, "'steps' is required"),
    "model with one other key": (LAMP.replace(MODEL, MODEL + "      keys: {ON: 0xCD}\n"), VALID),
    "remote_id alone": (LAMP.replace("      model: pure_clipse  # or pure_popup\n", ""), "needs a 'model'"),
    "remote_id and address": (
        LAMP.replace(MODEL, MODEL + '      address: "0123456789AB"\n'),
        "Cannot specify more than one of remote_id, address",
    ),
    "remote_id with a recorded code": (
        LAMP.replace(MODEL, MODEL + f'      keys: {{ON: "{"38" * 30}"}}\n'),
        "at most 255",
    ),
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
