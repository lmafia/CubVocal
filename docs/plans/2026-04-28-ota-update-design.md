# OTA Update Design

## Goal

Add OTA firmware updates for the StickS3 voice bot while keeping the device workflow simple for users and scriptable for development.

## Architecture

OTA uses the existing Mac helper as the coordinator:

```text
Web UI / CLI client
  -> HTTP API (/api/ota)
  -> running Mac helper server
  -> WebSocket OTA stream
  -> StickS3 firmware updater
```

The helper server remains the long-running process. A separate CLI client calls the helper's HTTP API, so command-line OTA requires the server to already be running.

## Entry Points

### Web UI

The config page adds a firmware upload card. The user selects a `firmware.bin`, starts OTA, and sees progress/status from the helper.

### CLI client

Add a separate command-line client module, for example:

```bash
python -m stick_voice_helper.client ota --file firmware.bin --host 127.0.0.1 --port 8080
```

The CLI does not connect directly to the device. It uploads the firmware to the helper server via HTTP and displays progress from the helper's OTA status endpoint.

## Helper Server API

Add HTTP endpoints to the existing config server:

- `POST /api/ota` — accepts `multipart/form-data` firmware upload, starts OTA if one WebSocket device is connected.
- `GET /api/ota/status` — returns current OTA state, progress, and last error.

The web page and CLI client share these endpoints.

## Device Protocol

Mac helper to device:

```json
{"type":"ota_begin","size":1736037,"sha256":"...","version":"0.0.2"}
{"type":"ota_chunk","offset":0,"bytes":4096}
<binary chunk>
{"type":"ota_end"}
{"type":"ota_abort"}
```

Device to Mac helper:

```json
{"type":"status","state":"update","ota_progress":42}
{"type":"status","state":"done"}
{"type":"status","state":"error","message":"ota_failed"}
```

Binary firmware data is sent over the existing WebSocket binary channel after each `ota_chunk` control message.

## Firmware Behavior

The firmware enters OTA mode after `ota_begin`:

1. Stop recording if active.
2. Disable the microphone.
3. Set UI state to `Update`.
4. Call `Update.begin(size)`.
5. Write each incoming binary chunk with `Update.write()`.
6. Track progress and report it to the helper.
7. On `ota_end`, validate SHA-256, call `Update.end(true)`, then restart.
8. On failure, call `Update.abort()` and report an error.

The current app remains bootable if OTA fails before completion.

## Partition Layout

The project should add an explicit 8MB OTA partition table. Current firmware is about 1.7MB, so two roughly 3MB app slots are sufficient.

Suggested layout:

- `nvs` — WiFi credentials and device settings.
- `otadata` — OTA boot metadata.
- `app0` — current/primary firmware slot.
- `app1` — OTA firmware slot.
- Optional filesystem partition can be omitted in the first version.

`platformio.ini` should reference this partition file so OTA behavior is deterministic.

## Constraints

First version supports WiFi/WebSocket OTA only. USB serial OTA is intentionally excluded because binary transfer and reboot handling would complicate the current serial protocol.

OTA requires:

- Device is connected to WiFi.
- Device has an active WebSocket connection to the helper.
- Helper server is running.
- Firmware binary fits into the OTA app partition.

## Testing

- Build firmware and verify binary size fits the OTA partition.
- Upload firmware through the web UI.
- Upload firmware through the CLI client.
- Verify progress reporting reaches web and CLI.
- Verify successful reboot runs the new firmware version.
- Test failure paths: no device connected, oversized firmware, interrupted upload, invalid SHA-256.
