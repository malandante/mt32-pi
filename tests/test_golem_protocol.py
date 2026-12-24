import unittest


MANUFACTURER = 0x7D
SIGNATURE = (0x47, 0x4C, 0x4D)
VERSION = 0x01

GET_STATUS = 0x00
SET_SYNTH = 0x01
SET_ROM_SET = 0x02
SET_SOUNDFONT = 0x03
SET_USB_OUT = 0x04
SET_PARAMETER = 0x05
SAVE = 0x06

PARAM_VOLUME = 0x00
PARAM_EFFECTS = 0x01
PARAM_MIDI_CHANNELS = 0x02
PARAM_USB_IN_THRU = 0x03
PARAM_KEYS_TO_NEXT = 0x04
PARAM_OPL3_BANK = 0x05
PARAM_LOUDNESS = 0x06
PARAM_AUDIO_OUTPUT = 0x09
PARAM_CPU_CLOCK = 0x0A
PARAM_AUDIO_LOAD = 0x0B
PARAM_AUDIO_PEAK = 0x0C
PARAM_TEMPERATURE = 0x0D
PARAM_AUDIO_GAPS = 0x0E

SYNTH_OPL3 = 0x02

ACCEPTED = 0x40
READY = 0x41
ERROR = 0x42
STATUS = 0x43


def request(transaction, command, payload=()):
    data = [0xF0, MANUFACTURER, *SIGNATURE, VERSION, transaction, command, *payload, 0xF7]
    _validate(data)
    return bytes(data)


def response(transaction, response_type, command, payload=()):
    data = [
        0xF0,
        MANUFACTURER,
        *SIGNATURE,
        VERSION,
        transaction,
        response_type,
        command,
        *payload,
        0xF7,
    ]
    _validate(data)
    return bytes(data)


def _validate(frame):
    if frame[0] != 0xF0 or frame[-1] != 0xF7:
        raise ValueError("not a complete SysEx frame")
    if any(value & 0x80 for value in frame[1:-1]):
        raise ValueError("SysEx data bytes must be 7-bit")


class GolemProtocolVectors(unittest.TestCase):
    def test_status_request(self):
        self.assertEqual(
            request(0x12, GET_STATUS),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 00 F7"),
        )

    def test_soundfont_511_request(self):
        self.assertEqual(
            request(0x12, SET_SOUNDFONT, (0x7F, 0x03)),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 03 7F 03 F7"),
        )

    def test_accepted_and_ready_keep_transaction_and_command(self):
        self.assertEqual(
            response(0x12, ACCEPTED, SET_SYNTH),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 40 01 F7"),
        )
        self.assertEqual(
            response(0x12, READY, SET_SYNTH, (0x01,)),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 41 01 01 F7"),
        )

    def test_status_payload(self):
        payload = (0x0F, 0x00, 0x03, 0x01, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 0F 00 03 01 02 7F 03 F7"),
        )

    def test_usb_out_bridge_exchange(self):
        self.assertEqual(
            request(0x12, SET_USB_OUT, (0x02,)),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 04 02 F7"),
        )
        self.assertEqual(
            response(0x12, ACCEPTED, SET_USB_OUT),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 40 04 F7"),
        )
        self.assertEqual(
            response(0x12, READY, SET_USB_OUT, (0x02, 0x01)),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 41 04 02 01 F7"),
        )

    def test_usb_out_query(self):
        self.assertEqual(
            request(0x13, SET_USB_OUT, (0x7F,)),
            bytes.fromhex("F0 7D 47 4C 4D 01 13 04 7F F7"),
        )

    def test_capabilities_with_usb_out(self):
        payload = (0x1F, 0x00, 0x03, 0x01, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 1F 00 03 01 02 7F 03 F7"),
        )

    def test_set_parameter_volume_exchange(self):
        self.assertEqual(
            request(0x21, SET_PARAMETER, (PARAM_VOLUME, 80)),
            bytes.fromhex("F0 7D 47 4C 4D 01 21 05 00 50 F7"),
        )
        self.assertEqual(
            response(0x21, ACCEPTED, SET_PARAMETER),
            bytes.fromhex("F0 7D 47 4C 4D 01 21 40 05 F7"),
        )
        self.assertEqual(
            response(0x21, READY, SET_PARAMETER, (PARAM_VOLUME, 80)),
            bytes.fromhex("F0 7D 47 4C 4D 01 21 41 05 00 50 F7"),
        )

    def test_set_parameter_query(self):
        self.assertEqual(
            request(0x22, SET_PARAMETER, (PARAM_MIDI_CHANNELS, 0x7F)),
            bytes.fromhex("F0 7D 47 4C 4D 01 22 05 02 7F F7"),
        )

    def test_audio_output_query(self):
        # Report only: I2S (2), no Next input
        self.assertEqual(
            request(0x24, SET_PARAMETER, (PARAM_AUDIO_OUTPUT, 0x7F)),
            bytes.fromhex("F0 7D 47 4C 4D 01 24 05 09 7F F7"),
        )
        self.assertEqual(
            response(0x24, READY, SET_PARAMETER, (PARAM_AUDIO_OUTPUT, 0x02)),
            bytes.fromhex("F0 7D 47 4C 4D 01 24 41 05 09 02 F7"),
        )

    def test_audio_route_set(self):
        # HDMI (1) with the Next's sound (4): saved, then the Pi restarts
        self.assertEqual(
            request(0x30, SET_PARAMETER, (PARAM_AUDIO_OUTPUT, 0x05)),
            bytes.fromhex("F0 7D 47 4C 4D 01 30 05 09 05 F7"),
        )
        self.assertEqual(
            response(0x30, ACCEPTED, SET_PARAMETER),
            bytes.fromhex("F0 7D 47 4C 4D 01 30 40 05 F7"),
        )
        self.assertEqual(
            response(0x30, READY, SET_PARAMETER, (PARAM_AUDIO_OUTPUT, 0x05)),
            bytes.fromhex("F0 7D 47 4C 4D 01 30 41 05 09 05 F7"),
        )

    def test_cpu_readings(self):
        # Query the CPU clock: 1500 MHz = 60 steps of 25 MHz
        self.assertEqual(
            request(0x31, SET_PARAMETER, (PARAM_CPU_CLOCK, 0x7F)),
            bytes.fromhex("F0 7D 47 4C 4D 01 31 05 0A 7F F7"),
        )
        self.assertEqual(
            response(0x31, READY, SET_PARAMETER, (PARAM_CPU_CLOCK, 60)),
            bytes.fromhex("F0 7D 47 4C 4D 01 31 41 05 0A 3C F7"),
        )
        # The peak load and the gaps count again after each query
        for parameter in (PARAM_AUDIO_LOAD, PARAM_AUDIO_PEAK, PARAM_TEMPERATURE, PARAM_AUDIO_GAPS):
            self.assertEqual(request(0x32, SET_PARAMETER, (parameter, 0x7F))[8], parameter)

    def test_keys_to_next(self):
        self.assertEqual(
            request(0x23, SET_PARAMETER, (PARAM_KEYS_TO_NEXT, 1)),
            bytes.fromhex("F0 7D 47 4C 4D 01 23 05 04 01 F7"),
        )

    def test_capabilities_with_set_parameter(self):
        payload = (0x3F, 0x00, 0x03, 0x01, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 3F 00 03 01 02 7F 03 F7"),
        )

    def test_save_and_clear(self):
        self.assertEqual(request(0x30, SAVE, (0x00,)), bytes.fromhex("F0 7D 47 4C 4D 01 30 06 00 F7"))
        self.assertEqual(request(0x31, SAVE, (0x01,)), bytes.fromhex("F0 7D 47 4C 4D 01 31 06 01 F7"))
        self.assertEqual(
            response(0x30, READY, SAVE, (0x00,)),
            bytes.fromhex("F0 7D 47 4C 4D 01 30 41 06 00 F7"),
        )

    def test_capabilities_with_save(self):
        payload = (0x7F, 0x00, 0x03, 0x01, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 7F 00 03 01 02 7F 03 F7"),
        )

    def test_opl3_engine_and_bank(self):
        self.assertEqual(request(0x40, SET_SYNTH, (SYNTH_OPL3,)), bytes.fromhex("F0 7D 47 4C 4D 01 40 01 02 F7"))
        self.assertEqual(
            response(0x40, READY, SET_SYNTH, (SYNTH_OPL3,)),
            bytes.fromhex("F0 7D 47 4C 4D 01 40 41 01 02 F7"),
        )
        self.assertEqual(
            request(0x41, SET_PARAMETER, (PARAM_OPL3_BANK, 72)),
            bytes.fromhex("F0 7D 47 4C 4D 01 41 05 05 48 F7"),
        )
        self.assertEqual(
            response(0x41, READY, SET_PARAMETER, (PARAM_OPL3_BANK, 72)),
            bytes.fromhex("F0 7D 47 4C 4D 01 41 41 05 05 48 F7"),
        )

    def test_loudness(self):
        self.assertEqual(
            request(0x42, SET_PARAMETER, (PARAM_LOUDNESS, 1)),
            bytes.fromhex("F0 7D 47 4C 4D 01 42 05 06 01 F7"),
        )

    def test_status_with_opl3(self):
        # all three engines available (bit 2 = OPL3), OPL3 active
        payload = (0x7F, 0x00, 0x07, SYNTH_OPL3, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 7F 00 07 02 02 7F 03 F7"),
        )

    def test_capabilities_with_get_info(self):
        # bit 7 (sound-parameter protocol) is the low bit of cap-high
        payload = (0x7F, 0x01, 0x07, SYNTH_OPL3, 0x02, 0x7F, 0x03)
        self.assertEqual(
            response(0x12, STATUS, GET_STATUS, payload),
            bytes.fromhex("F0 7D 47 4C 4D 01 12 43 00 7F 01 07 02 02 7F 03 F7"),
        )

    def test_rejects_non_seven_bit_payload(self):
        with self.assertRaises(ValueError):
            request(0x12, SET_SYNTH, (0x80,))


def roland_dt1(address_and_data):
    """What CMT32Synth::QueueRolandWrite sends after an MT-32 reset."""
    checksum = (128 - (sum(address_and_data) & 0x7F)) & 0x7F
    return bytes([0xF0, 0x41, 0x10, 0x16, 0x12, *address_and_data, checksum, 0xF7])


class MT32KeptSettings(unittest.TestCase):
    def test_alternate_channels_after_reset(self):
        self.assertEqual(
            roland_dt1((0x10, 0x00, 0x0D, 0, 1, 2, 3, 4, 5, 6, 7, 9)),
            bytes.fromhex("F0 41 10 16 12 10 00 0D 00 01 02 03 04 05 06 07 09 3E F7"),
        )

    def test_master_volume_after_reset(self):
        self.assertEqual(
            roland_dt1((0x10, 0x00, 0x16, 80)),
            bytes.fromhex("F0 41 10 16 12 10 00 16 50 0A F7"),
        )


if __name__ == "__main__":
    unittest.main()
