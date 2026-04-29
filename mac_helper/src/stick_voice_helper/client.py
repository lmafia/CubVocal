"""CLI client for the running StickS3 voice helper server."""

from __future__ import annotations

import argparse
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="StickS3 voice helper CLI client")
    subcommands = parser.add_subparsers(dest="command")

    ota = subcommands.add_parser("ota", help="Upload firmware via the running helper server")
    ota.add_argument("--file", required=True, help="Path to firmware.bin")
    ota.add_argument("--host", default="127.0.0.1", help="Helper HTTP host")
    ota.add_argument("--port", type=int, default=8080, help="Helper HTTP port")
    ota.add_argument("--version", default="0.0.0", help="Firmware version label")

    return parser


def _multipart_body(field_name: str, filename: str, payload: bytes, boundary: str) -> bytes:
    parts = [
        f"--{boundary}".encode(),
        f'Content-Disposition: form-data; name="{field_name}"; filename="{filename}"'.encode(),
        b"Content-Type: application/octet-stream",
        b"",
        payload,
        f"--{boundary}--".encode(),
        b"",
    ]
    return b"\r\n".join(parts)


def run_ota(args: argparse.Namespace) -> int:
    firmware_path = args.file
    if not os.path.isfile(firmware_path):
        print(f"file not found: {firmware_path}")
        return 1

    with open(firmware_path, "rb") as f:
        firmware = f.read()
    if not firmware:
        print("firmware file is empty")
        return 1

    base_url = f"http://{args.host}:{args.port}"
    boundary = "----StickS3OtaBoundary"
    body = _multipart_body("firmware", os.path.basename(firmware_path), firmware, boundary)
    url = f"{base_url}/api/ota?version={urllib.parse.quote(args.version)}"
    request = urllib.request.Request(
        url,
        data=body,
        headers={"Content-Type": f"multipart/form-data; boundary={boundary}"},
        method="POST",
    )

    print(f"Uploading {firmware_path} ({len(firmware)} bytes) to {base_url}...")
    try:
        with urllib.request.urlopen(request, timeout=300) as response:
            result = json.loads(response.read().decode("utf-8"))
    except urllib.error.HTTPError as exc:
        error_body = exc.read().decode("utf-8")
        try:
            result = json.loads(error_body)
            print(result.get("message", error_body))
        except json.JSONDecodeError:
            print(error_body)
        return 1
    except urllib.error.URLError as exc:
        print(f"cannot reach helper server: {exc}")
        return 1

    if result.get("status") != "ok":
        print(result.get("message", "OTA failed"))
        return 1

    print(result.get("message", "OTA started"))
    print(f"sha256: {result.get('sha256', '')}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.command == "ota":
        return run_ota(args)
    parser.print_help()
    return 1


def cli() -> None:
    raise SystemExit(main(sys.argv[1:]))


if __name__ == "__main__":
    cli()
