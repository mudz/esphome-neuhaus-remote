"""Learns the keys of a Neuhaus 2.4 GHz remote and sends them with a CC2500 radio. Never sends by itself at boot."""

import re

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation, pins
from esphome.components import spi
from esphome.const import CONF_ID, CONF_KEY, CONF_TRIGGER_ID

DEPENDENCIES = ["spi"]
MULTI_CONF = False

CONF_PA_EN_PIN = "pa_en_pin"
CONF_LNA_EN_PIN = "lna_en_pin"
CONF_TX_POWER = "tx_power"
CONF_REMOTES = "remotes"
CONF_ADDRESS = "address"
CONF_KEYS = "keys"
CONF_ON_KEY = "on_key"
CONF_HOLD = "hold"

ns = cg.esphome_ns.namespace("neuhaus_remote")
NeuhausRadio = ns.class_("NeuhausRadio", cg.Component, spi.SPIDevice)
Remote = ns.class_("Remote")
KeyTrigger = ns.class_("KeyTrigger", automation.Trigger.template(cg.std_string))
PressAction = ns.class_("PressAction", automation.Action)
LearnStartAction = ns.class_("LearnStartAction", automation.Action)
LearnFinishAction = ns.class_("LearnFinishAction", automation.Action)


# Codes are masked in the output of "esphome config"
sensitive = getattr(cv, "sensitive", lambda validator: validator)


def key_name(value):
    # YAML reads an unquoted ON / OFF as true / false, and ESPHome turns that into text for mapping keys
    if isinstance(value, bool) or value in ("True", "False"):
        return "ON" if str(value) == "True" else "OFF"
    value = cv.string_strict(value)
    if not re.fullmatch(r"[A-Za-z0-9_]{1,24}", value):
        raise cv.Invalid("Key names may only use letters, digits and _ (at most 24)")
    return value


def hex_string(digits):
    def validator(value):
        value = re.sub(r"[\s:]", "", cv.string_strict(value)).upper()
        if not re.fullmatch(rf"[0-9A-F]{{{digits}}}", value):
            raise cv.Invalid(f"Expected {digits} hex digits as printed by learn mode, in quotes")
        return value

    return validator


def keys_schema(value):
    if not isinstance(value, dict) or not value:
        raise cv.Invalid("Expected a list of 'NAME: \"code\"' lines from learn mode")
    result = {}
    code = sensitive(hex_string(60))
    for name, data in value.items():
        with cv.prepend_path(name):
            name = key_name(name)
            if name in result:
                raise cv.Invalid(f"Key {name} is there twice")
            result[name] = code(data)
    return result


REMOTE_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_ID): cv.declare_id(Remote),
        cv.Required(CONF_ADDRESS): sensitive(hex_string(12)),
        cv.Required(CONF_KEYS): keys_schema,
        # The original remote was used: once per key press, x = key name
        cv.Optional(CONF_ON_KEY): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(KeyTrigger)}
        ),
    }
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(NeuhausRadio),
            cv.Required(CONF_PA_EN_PIN): pins.gpio_output_pin_schema,
            cv.Required(CONF_LNA_EN_PIN): pins.gpio_output_pin_schema,
            # CC2500 PATABLE value, before the board's amplifier: 0xC6 = -12 dBm
            cv.Optional(CONF_TX_POWER, default=0xC6): cv.hex_uint8_t,
            cv.Optional(CONF_REMOTES, default=[]): cv.ensure_list(REMOTE_SCHEMA),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(spi.spi_device_schema(cs_pin_required=True))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await spi.register_spi_device(var, config)
    cg.add(var.set_pa_en(await cg.gpio_pin_expression(config[CONF_PA_EN_PIN])))
    cg.add(var.set_lna_en(await cg.gpio_pin_expression(config[CONF_LNA_EN_PIN])))
    cg.add(var.set_power(config[CONF_TX_POWER]))
    for conf in config[CONF_REMOTES]:
        remote = cg.new_Pvariable(conf[CONF_ID], var, str(conf[CONF_ID]), conf[CONF_ADDRESS])
        cg.add(var.add_remote(remote))
        for name, code in conf[CONF_KEYS].items():
            cg.add(remote.add_key(name, code))
        for trigger_conf in conf.get(CONF_ON_KEY, []):
            trigger = cg.new_Pvariable(trigger_conf[CONF_TRIGGER_ID], remote)
            await automation.build_automation(trigger, [(cg.std_string, "x")], trigger_conf)


@automation.register_action(
    "neuhaus_remote.press",
    PressAction,
    cv.Schema(
        {
            cv.Required(CONF_ID): cv.use_id(Remote),
            cv.Required(CONF_KEY): cv.templatable(key_name),
            # One brightness/colour step takes 200 ms
            cv.Optional(CONF_HOLD, default="300ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(max=cv.TimePeriod(milliseconds=2000)),
            ),
        }
    ),
    synchronous=True,
)
async def press_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg, await cg.get_variable(config[CONF_ID]))
    cg.add(var.set_key(await cg.templatable(config[CONF_KEY], args, cg.std_string)))
    cg.add(var.set_hold(config[CONF_HOLD].total_milliseconds))
    return var


LEARN_SCHEMA = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(NeuhausRadio)})


@automation.register_action("neuhaus_remote.learn_start", LearnStartAction, LEARN_SCHEMA, synchronous=True)
@automation.register_action("neuhaus_remote.learn_finish", LearnFinishAction, LEARN_SCHEMA, synchronous=True)
async def learn_to_code(config, action_id, template_arg, args):
    return cg.new_Pvariable(action_id, template_arg, await cg.get_variable(config[CONF_ID]))
