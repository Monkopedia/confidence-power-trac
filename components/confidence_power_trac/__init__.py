from esphome import automation, pins
import esphome.codegen as cg
from esphome.components import esp32
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MAX_SPEED

DEPENDENCIES = ["api", "esp32", "network"]

CONF_CONNECTION_TIMEOUT = "connection_timeout"
CONF_DATA_PIN = "data_pin"
CONF_MAGNET_PIN = "magnet_pin"
CONF_ON_CHANGE = "on_change"

ns = cg.global_ns.namespace("confidence_power_trac")
Treadmill = ns.class_("Treadmill", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Treadmill),
        cv.Required(CONF_DATA_PIN): pins.internal_gpio_output_pin_schema,
        cv.Required(CONF_MAGNET_PIN): pins.internal_gpio_input_pin_schema,
        # km/h. The display's own top speed is 10.
        cv.Optional(CONF_MAX_SPEED, default=6.0): cv.float_range(min=1.0, max=10.0),
        cv.Optional(
            CONF_CONNECTION_TIMEOUT, default="10s"
        ): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_ON_CHANGE): automation.validate_automation(),
    }
).extend(cv.COMPONENT_SCHEMA)

CALLBACKS = (automation.CallbackAutomation(CONF_ON_CHANGE, "add_on_change_callback"),)


async def to_code(config):
    esp32.include_builtin_idf_component("esp_driver_rmt")
    var = cg.new_Pvariable(config[CONF_ID], round(config[CONF_MAX_SPEED] * 10))
    await cg.register_component(var, config)
    cg.add(var.set_data_pin(await cg.gpio_pin_expression(config[CONF_DATA_PIN])))
    cg.add(var.set_magnet_pin(await cg.gpio_pin_expression(config[CONF_MAGNET_PIN])))
    cg.add(var.set_connection_timeout(config[CONF_CONNECTION_TIMEOUT]))
    await automation.build_callback_automations(var, config, CALLBACKS)
