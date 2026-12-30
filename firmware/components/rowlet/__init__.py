"""Rowlet: talks with Google's Gemini by voice, shows a pet on its display and works as a remote control."""

from esphome import pins
import esphome.codegen as cg
from esphome.components import esp32, i2c, output, remote_base, time
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_LATITUDE, CONF_LONGITUDE, CONF_TIME_ID

DEPENDENCIES = ["esp32", "network", "wifi", "i2c", "psram"]
AUTO_LOAD = ["audio", "microphone", "output", "remote_base"]

rowlet_ns = cg.global_ns.namespace("rowlet")
Rowlet = rowlet_ns.class_("Rowlet", cg.Component, i2c.I2CDevice)
CleanMic = rowlet_ns.class_("CleanMic")

CONF_MIC = "clean_microphone_id"
CONF_SENDER = "transmitter_id"
CONF_PINS = {k: k for k in ("mic_ws_pin", "mic_sck_pin", "mic_sd_pin", "amp_bclk_pin", "amp_lrc_pin", "amp_din_pin")}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Rowlet),
            cv.Required(CONF_MIC): cv.use_id(CleanMic),
            cv.Required(CONF_SENDER): cv.use_id(remote_base.RemoteTransmitterBase),
            cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
            **{cv.Required(p): pins.internal_gpio_pin_number for p in CONF_PINS},
            cv.Optional("front_microphone", default="left"): cv.one_of("left", "right", lower=True),
            cv.Required("red"): cv.use_id(output.FloatOutput),
            cv.Required("green"): cv.use_id(output.FloatOutput),
            cv.Required("blue"): cv.use_id(output.FloatOutput),
            cv.Required("place"): cv.string,
            cv.Required(CONF_LATITUDE): cv.float_range(min=-90, max=90),
            cv.Required(CONF_LONGITUDE): cv.float_range(min=-180, max=180),
            cv.Optional("people", default=""): cv.string,
            cv.Optional("call_me", default=""): cv.string,
            cv.Optional("theatre_start", default=25): cv.int_range(min=0, max=100),
            cv.Optional("tests", default=False): cv.boolean,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(i2c.i2c_device_schema(0x3C))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)
    cg.add(var.set_mic(await cg.get_variable(config[CONF_MIC])))
    cg.add(var.set_sender(await cg.get_variable(config[CONF_SENDER])))
    cg.add(var.set_clock(await cg.get_variable(config[CONF_TIME_ID])))
    cg.add(var.set_lights(*[await cg.get_variable(config[k]) for k in ("red", "green", "blue")]))
    cg.add(var.set_pins(*[config[p] for p in CONF_PINS], config["front_microphone"] == "left"))
    cg.add(var.set_home(config["place"], config[CONF_LATITUDE], config[CONF_LONGITUDE], config["people"], config["call_me"]))
    cg.add(var.set_theatre_start(config["theatre_start"]))
    cg.add(var.set_tests(config["tests"]))
    esp32.request_tls()
    esp32.require_certificate_bundle()
    esp32.require_mbedtls_tls_extras(["CONFIG_MBEDTLS_CLIENT_SSL_SESSION_TICKETS"])  # a second call to Google is greeted faster
    esp32.add_idf_sdkconfig_option("CONFIG_ESP_TLS_CLIENT_SESSION_TICKETS", True)
    esp32.include_builtin_idf_component("esp_http_server")
    esp32.include_builtin_idf_component("esp_driver_i2s")
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_MAX_SOCKETS", 20)
    esp32.add_idf_sdkconfig_option("CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC", True)      # the encrypted line lives in the big memory
    esp32.add_idf_sdkconfig_option("CONFIG_SPIRAM_USE_CAPS_ALLOC", False)          # long texts (the notes, what the model is told) go into the big memory by themselves.
    esp32.add_idf_sdkconfig_option("CONFIG_SPIRAM_USE_MALLOC", True)               # The small fast one is for Wi-Fi and sound. It was nearly full before: 10 kB left
    esp32.add_idf_sdkconfig_option("CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL", 2048)
    esp32.add_idf_sdkconfig_option("CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL", 49152)
    esp32.add_idf_sdkconfig_option("CONFIG_HTTPD_MAX_REQ_HDR_LEN", 1024)
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCP_WND_DEFAULT", 20160)            # 14 packets on the way. More would need too much of the small fast memory
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCP_RECVMBOX_SIZE", 40)             # must hold more packets than the line above allows. With less, packets are thrown away and the voice stops for 0.2 s each time
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCPIP_RECVMBOX_SIZE", 64)
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCP_OOSEQ_MAX_PBUFS", 12)
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCP_SACK_OUT", True)                # after a lost packet only that one is sent again
    esp32.add_idf_sdkconfig_option("CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM", 32)
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_STATS", True)
    esp32.add_idf_sdkconfig_option("CONFIG_LWIP_TCP_SND_BUF_DEFAULT", 28800)
