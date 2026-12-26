"""wakeword_capture: stream the audio the wake-word model hears to a PC, over UDP.

For collecting wake-word training data in situ. Attach it to the same microphone,
channel and gain as micro_wake_word, so the recording is exactly the model's input
(16 kHz, 16-bit, mono). Off until started; start/stop from a switch or the API.

Packet format (little-endian), one per 512 samples (32 ms):
  0  4  magic b"WWC1"
  4  4  uint32 sequence number, from 0 at each start
  8  4  uint32 total bytes dropped on the device since start (ring buffer overflow)
 12  2  uint16 sample rate
 14  2  uint16 samples in this packet
 16  -  int16 samples
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components import microphone
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MICROPHONE, CONF_PORT, PLATFORM_ESP32

AUTO_LOAD = ["audio", "ring_buffer"]
DEPENDENCIES = ["microphone", "network"]

CONF_TARGET = "target"

wakeword_capture_ns = cg.esphome_ns.namespace("wakeword_capture")
WakewordCapture = wakeword_capture_ns.class_("WakewordCapture", cg.Component)

CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(WakewordCapture),
            cv.Required(CONF_MICROPHONE): microphone.microphone_source_schema(
                min_bits_per_sample=16, max_bits_per_sample=16, max_channels=1
            ),
            cv.Required(CONF_TARGET): cv.ipv4address,
            cv.Optional(CONF_PORT, default=9910): cv.port,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on([PLATFORM_ESP32]),
)

FINAL_VALIDATE_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_MICROPHONE): microphone.final_validate_microphone_source_schema(
            "wakeword_capture"
        ),
    },
    extra=cv.ALLOW_EXTRA,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    mic_source = await microphone.microphone_source_to_code(config[CONF_MICROPHONE], passive=False)
    cg.add(var.set_microphone_source(mic_source))
    cg.add(var.set_target(str(config[CONF_TARGET]), config[CONF_PORT]))


ACTION_SCHEMA = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(WakewordCapture)})
automation.register_apply_action("wakeword_capture.start", ACTION_SCHEMA, automation.ApplyCall("start()"))
automation.register_apply_action("wakeword_capture.stop", ACTION_SCHEMA, automation.ApplyCall("stop()"))
