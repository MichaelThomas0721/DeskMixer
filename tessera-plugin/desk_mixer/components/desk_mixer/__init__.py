"""Desk Mixer: the ESPHome side. register_plugin() reads the id, version, tile memory and texts from the manifest."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import smart_display
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display"]

desk_mixer_ns = cg.esphome_ns.namespace("desk_mixer")
DeskMixer = desk_mixer_ns.class_("DeskMixer", cg.Component)

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(DeskMixer)}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
