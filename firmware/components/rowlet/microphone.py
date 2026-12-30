"""The cleaned sound of Rowlet's front microphone, offered to ESPHome as a microphone."""

import esphome.codegen as cg
from esphome.components import audio, microphone
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_NUM_CHANNELS

from . import rowlet_ns

CleanMic = rowlet_ns.class_("CleanMic", microphone.Microphone)


def _limits(config):
    audio.set_stream_limits(min_bits_per_sample=16, max_bits_per_sample=16, min_channels=1, max_channels=1, min_sample_rate=16000, max_sample_rate=16000)(config)
    return config


CONFIG_SCHEMA = cv.All(
    microphone.MICROPHONE_SCHEMA.extend({cv.GenerateID(): cv.declare_id(CleanMic), cv.Optional(CONF_NUM_CHANNELS, default=1): 1}),
    _limits,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await microphone.register_microphone(var, config)
