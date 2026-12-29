"""Library of known lamps. How to add yours: CONTRIBUTING.md.

keys          key name -> key number, as printed by learn mode
steps         key presses from darkest to brightest
color_keys    keys that jump to a fixed color
night_exit    key that brings the normal light back after NIGHT
All except keys are defaults for the light and can be changed there.
"""

# The same on every remote seen so far. Only ON and the four keys in the middle differ
COMMON_KEYS = {
    "WARMER": 0xD3,
    "TIMER": 0xD4,
    "PLUS": 0xD6,
    "OFF": 0xD8,
    "MINUS": 0xD9,
    "NIGHT": 0xDA,
    "COLDER": 0xDC,
}

MODELS = {
    # Neuhaus PURE Clipse, pendant with upper and lower light, 100.587.xx, remote E0040155
    "pure_clipse": {
        "keys": {**COMMON_KEYS, "ON": 0xD5, "UP_LIGHT": 0xD1, "DOWN_LIGHT": 0xD2, "BOTH": 0xD7, "SELECT": 0xDB},
        "steps": 14,
        "night_exit": "BOTH",
    },
    # Neuhaus PURE Popup, pendant, 100.588.xx
    "pure_popup": {
        "keys": {**COMMON_KEYS, "ON": 0xCD, "K4000": 0xD1, "K2200": 0xD2, "K5000": 0xD7, "K3000": 0xDB},
        "steps": 11,
        "color_keys": {"K2200": "2200 K", "K3000": "3000 K", "K4000": "4000 K", "K5000": "5000 K"},
    },
}
