"""Music player: the ESPHome side. register_plugin() reads the id, version, tile memory and texts from the manifest."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import smart_display
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display"]

music_player_ns = cg.esphome_ns.namespace("music_player")
MusicPlayer = music_player_ns.class_("MusicPlayer", cg.Component)

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(MusicPlayer)}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
