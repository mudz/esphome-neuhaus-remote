"""Light entity for a Neuhaus lamp. The lamp only knows relative steps and reports nothing, so the state is counted."""

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import light
from esphome.const import (
    CONF_COLD_WHITE_COLOR_TEMPERATURE,
    CONF_DEFAULT_TRANSITION_LENGTH,
    CONF_ID,
    CONF_MODEL,
    CONF_OUTPUT_ID,
    CONF_WARM_WHITE_COLOR_TEMPERATURE,
)

from . import CONF_KEYS, CONF_REMOTES, Remote, key_name, ns
from .models import MODELS

DEPENDENCIES = ["neuhaus_remote"]
CONF_REMOTE = "remote"
CONF_STEPS = "steps"
CONF_NIGHT_EXIT = "night_exit"
CONF_COLOR_KEYS = "color_keys"
CONF_UPPER = "upper"
CONF_LOWER = "lower"
CONF_SELECT_TIMEOUT = "select_timeout"

NeuhausLight = ns.class_("NeuhausLight", light.LightOutput, cg.Component)
NeuhausPartLight = ns.class_("NeuhausPartLight", light.LightOutput)
NeuhausDualLight = ns.class_("NeuhausDualLight", NeuhausPartLight, cg.Component)
Part = ns.enum("Part")
PARTS = {CONF_UPPER: Part.UPPER, CONF_LOWER: Part.LOWER}


def color_keys(value):
    if not isinstance(value, dict):
        raise cv.Invalid("Expected 'KEY: color temperature' lines, for example 'K3000: 3000 K'")
    return {key_name(k): cv.color_temperature(v) for k, v in value.items()}


def check_range(config):
    cold, warm = config[CONF_COLD_WHITE_COLOR_TEMPERATURE], config[CONF_WARM_WHITE_COLOR_TEMPERATURE]
    if cold >= warm:
        raise cv.Invalid("cold_white_color_temperature must be colder (more Kelvin) than the warm one")
    for key, value in config.get(CONF_COLOR_KEYS, {}).items():
        if not cold - 1 <= value <= warm + 1:
            raise cv.Invalid(f"{key} is outside the cold/warm range", path=[CONF_COLOR_KEYS])
    return config


def check_parts(config):
    if (CONF_UPPER in config) != (CONF_LOWER in config):
        raise cv.Invalid("'upper' and 'lower' belong together")
    if CONF_UPPER not in config:
        if CONF_SELECT_TIMEOUT in config:
            raise cv.Invalid("'select_timeout' is only for lamps with 'upper' and 'lower'")
        return config
    for key in (CONF_NIGHT_EXIT, CONF_COLOR_KEYS):
        if config.get(key):
            raise cv.Invalid(f"'{key}' cannot be used together with 'upper' and 'lower'")
    config[CONF_OUTPUT_ID].type = NeuhausDualLight
    return config


PART_SCHEMA = light.BRIGHTNESS_ONLY_LIGHT_SCHEMA.extend(
    {
        cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(NeuhausPartLight),
        cv.Optional(CONF_DEFAULT_TRANSITION_LENGTH, default="0s"): cv.positive_time_period_milliseconds,
    }
)

CONFIG_SCHEMA = cv.All(
    light.BRIGHTNESS_ONLY_LIGHT_SCHEMA.extend(
        {
            cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(NeuhausLight),
            # The lamp moves in steps of its own, a transition has no effect
            cv.Optional(CONF_DEFAULT_TRANSITION_LENGTH, default="0s"): cv.positive_time_period_milliseconds,
            cv.Required(CONF_REMOTE): cv.use_id(Remote),
            # Default from the library if the remote has a model, like night_exit and color_keys
            cv.Optional(CONF_STEPS): cv.int_range(2, 50),
            cv.Optional(CONF_COLD_WHITE_COLOR_TEMPERATURE, default="5000 K"): cv.color_temperature,
            cv.Optional(CONF_WARM_WHITE_COLOR_TEMPERATURE, default="2200 K"): cv.color_temperature,
            # Key that brings the normal light back after NIGHT
            cv.Optional(CONF_NIGHT_EXIT): key_name,
            # Keys that jump to a fixed color temperature
            cv.Optional(CONF_COLOR_KEYS): color_keys,
            # Lamps with an upper and a lower light: one more light entity for each
            cv.Optional(CONF_UPPER): PART_SCHEMA,
            cv.Optional(CONF_LOWER): PART_SCHEMA,
            # How long the lamp surely remembers what SELECT has chosen
            cv.Optional(CONF_SELECT_TIMEOUT): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(milliseconds=1500), max=cv.TimePeriod(seconds=10)),
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    check_range,
    check_parts,
)


def model_defaults(config, remote):
    model = MODELS.get(remote.get(CONF_MODEL), {})
    if CONF_STEPS not in config:
        if CONF_STEPS not in model:
            raise cv.Invalid("'steps' is required: the number of key presses from darkest to brightest")
        config[CONF_STEPS] = model[CONF_STEPS]
    if CONF_COLOR_KEYS not in config:
        config[CONF_COLOR_KEYS] = {}
        if CONF_UPPER not in config:
            colors = {k: cv.color_temperature(v) for k, v in model.get(CONF_COLOR_KEYS, {}).items()}
            cold, warm = config[CONF_COLD_WHITE_COLOR_TEMPERATURE], config[CONF_WARM_WHITE_COLOR_TEMPERATURE]
            config[CONF_COLOR_KEYS] = {k: v for k, v in colors.items() if cold - 1 <= v <= warm + 1}
    if CONF_NIGHT_EXIT not in config and CONF_UPPER not in config and CONF_NIGHT_EXIT in model:
        config[CONF_NIGHT_EXIT] = model[CONF_NIGHT_EXIT]


def _final_validate(config):
    remotes = fv.full_config.get()["neuhaus_remote"][CONF_REMOTES]
    remote = next(r for r in remotes if r[CONF_ID].id == config[CONF_REMOTE].id)
    keys = remote[CONF_KEYS]
    model_defaults(config, remote)
    needed = {"ON", "OFF", "PLUS", "MINUS", *config[CONF_COLOR_KEYS]}
    if CONF_NIGHT_EXIT in config:
        needed.add(config[CONF_NIGHT_EXIT])
    if CONF_UPPER in config:
        needed |= {"WARMER", "COLDER", "UP_LIGHT", "DOWN_LIGHT", "BOTH", "SELECT"}
    if "WARMER" in keys or "COLDER" in keys or config[CONF_COLOR_KEYS]:
        needed |= {"WARMER", "COLDER"}
    missing = sorted(needed - set(keys))
    if missing:
        raise cv.Invalid(
            f"The light needs these keys in remote '{remote[CONF_ID].id}': {', '.join(missing)}. "
            "Rename the KEY_n lines from learn mode, or check the model"
        )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_OUTPUT_ID])
    await cg.register_component(var, config)
    await light.register_light(var, config)
    cold, warm = config[CONF_COLD_WHITE_COLOR_TEMPERATURE], config[CONF_WARM_WHITE_COLOR_TEMPERATURE]
    cg.add(var.set_range(config[CONF_STEPS], cold, warm))
    for key, value in config[CONF_COLOR_KEYS].items():
        cg.add(var.add_color_key(key, value))
    if CONF_NIGHT_EXIT in config:
        cg.add(var.set_night_exit(config[CONF_NIGHT_EXIT]))
    for name, part in PARTS.items():
        if name in config:
            part_var = cg.new_Pvariable(config[name][CONF_OUTPUT_ID])
            await light.register_light(part_var, config[name])
            cg.add(var.set_part(part, part_var))
    if CONF_SELECT_TIMEOUT in config:
        cg.add(var.set_select_timeout(config[CONF_SELECT_TIMEOUT].total_milliseconds))
    cg.add(var.set_remote(await cg.get_variable(config[CONF_REMOTE])))
