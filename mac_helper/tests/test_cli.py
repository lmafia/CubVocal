from stick_voice_helper.server import build_parser


def test_cli_has_serial_subcommand():
    args = build_parser().parse_args(["serial", "--port", "/dev/cu.usbmodem1101"])

    assert args.command == "serial"
    assert args.port == "/dev/cu.usbmodem1101"


def test_cli_has_doctor_subcommand():
    args = build_parser().parse_args(["doctor"])

    assert args.command == "doctor"
