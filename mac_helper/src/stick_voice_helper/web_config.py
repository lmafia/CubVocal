"""HTTP config page for StickS3 voice bot — supports both serial and WebSocket modes."""

from __future__ import annotations

import asyncio
import hashlib
import json
import socket
import threading
from typing import Any

from aiohttp import web


def _get_local_ip() -> str:
    """Get the local WiFi IP address, prioritizing physical interfaces."""
    import subprocess
    import sys

    # macOS: try en0 (WiFi) first
    if sys.platform == "darwin":
        for iface in ("en0", "en1"):
            try:
                result = subprocess.run(
                    ["ipconfig", "getifaddr", iface],
                    capture_output=True, text=True, timeout=2,
                )
                ip = result.stdout.strip()
                if ip:
                    return ip
            except Exception:
                pass

    # Linux: try common WiFi interfaces
    if sys.platform == "linux":
        for iface in ("wlan0", "wlp2s0", "eth0"):
            try:
                result = subprocess.run(
                    ["ip", "-4", "addr", "show", iface],
                    capture_output=True, text=True, timeout=2,
                )
                for line in result.stdout.splitlines():
                    if "inet " in line:
                        ip = line.strip().split()[1].split("/")[0]
                        if ip:
                            return ip
            except Exception:
                pass

    # Fallback: socket trick (may return VPN IP)
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


class SerialBridge:
    """Thread-safe bridge to push config and query device over USB serial."""

    def __init__(self):
        self._serial_port = None
        self._lock = threading.Lock()
        self._port_name: str = ""
        # Device info (updated from serial messages)
        self.device_name: str = ""
        self.device_fw: str = ""
        self.device_state: str = ""
        self.battery: int = -1
        self.brightness: int = -1
        self.last_error: str = ""

    def set_serial(self, serial_port, port_name: str = "") -> None:
        with self._lock:
            self._serial_port = serial_port
            self._port_name = port_name
            self.device_name = ""
            self.device_fw = ""
            self.device_state = "connecting"

    def clear_serial(self) -> None:
        with self._lock:
            self._serial_port = None
            self.device_state = ""
            self.device_name = ""
            self.device_fw = ""
            self.battery = -1

    @property
    def connected(self) -> bool:
        if self._serial_port is None:
            return False
        # Check the device file still exists (catches USB disconnect on macOS).
        import os
        if self._port_name and not os.path.exists(self._port_name):
            return False
        return True

    @property
    def port_name(self) -> str:
        return self._port_name

    def update_device_info(self, device: str = "", firmware: str = "", state: str = "", battery: int = -1, brightness: int = -1) -> None:
        """Called from serial loop when device sends hello/status messages."""
        with self._lock:
            if device:
                self.device_name = device
            if firmware:
                self.device_fw = firmware
            if state:
                self.device_state = state
            if battery >= 0:
                self.battery = battery
            if brightness >= 0:
                self.brightness = brightness

    def update_battery_brightness(self, battery: int, brightness: int) -> None:
        """Update battery and brightness from device status (always, even if -1)."""
        with self._lock:
            self.battery = battery
            self.brightness = brightness

    def send_brightness(self, value: int) -> bool:
        """Send brightness command to device over serial."""
        with self._lock:
            if self._serial_port is None:
                return False
            try:
                msg = json.dumps({"type": "brightness", "value": value}, separators=(",", ":")) + "\n"
                self._serial_port.write(msg.encode("utf-8"))
                return True
            except Exception as exc:
                self.last_error = str(exc)
                return False

    def send_device_config(self, config: dict) -> bool:
        with self._lock:
            if self._serial_port is None:
                return False
            try:
                msg = json.dumps({"type": "device_config", **config}, separators=(",", ":")) + "\n"
                self._serial_port.write(msg.encode("utf-8"))
                return True
            except Exception as exc:
                self.last_error = str(exc)
                return False

    def send_playback(self, name: str) -> bool:
        with self._lock:
            if self._serial_port is None:
                return False
            try:
                msg = json.dumps({"type": "playback", "name": name}, separators=(",", ":")) + "\n"
                self._serial_port.write(msg.encode("utf-8"))
                return True
            except Exception as exc:
                self.last_error = str(exc)
                return False

    def send_config(self, config: dict) -> bool:
        """Send config JSON to device over serial. Returns True if sent."""
        with self._lock:
            if self._serial_port is None:
                return False
            try:
                msg = json.dumps({
                    "type": "config",
                    "wifi_ssid": config.get("ssid", ""),
                    "wifi_password": config.get("password", ""),
                    "server_host": config.get("host", ""),
                    "server_port": int(config.get("port", 8765)),
                }, separators=(",", ":")) + "\n"
                self._serial_port.write(msg.encode("utf-8"))
                return True
            except Exception as exc:
                self.last_error = str(exc)
                return False

    def get_status(self) -> dict:
        """Return current bridge status for the API."""
        with self._lock:
            return {
                "serial_connected": self.connected,
                "serial_port": self._port_name,
                "device_name": self.device_name,
                "device_fw": self.device_fw,
                "device_state": self.device_state,
                "battery": self.battery,
                "brightness": self.brightness,
                "last_error": self.last_error,
            }


# Module-level bridge instance, shared between serial loop and HTTP server
serial_bridge = SerialBridge()

# WebSocket connection tracking (updated from WS handler)
_ws_connections: int = 0
_ws_device_info: dict = {}
_ws_ref = None  # reference to active websocket for sending commands
_ota_state: str = "idle"
_ota_progress: int = 0
_ota_error: str = ""


def ws_device_connected(device_name: str = "", firmware: str = "", ws=None) -> None:
    global _ws_connections, _ws_device_info, _ws_ref
    if ws is not None and ws is not _ws_ref:
        _ws_connections += 1
        _ws_ref = ws
    elif ws is not None:
        _ws_ref = ws
    # Extract device IP from websocket remote_address
    device_ip = _ws_device_info.get("device_ip", "")
    if not device_ip and ws is not None:
        try:
            ra = ws.remote_address
            if ra:
                device_ip = ra[0] if isinstance(ra, (list, tuple)) else str(ra)
        except Exception:
            pass
    if device_name:
        _ws_device_info["device_name"] = device_name
    if firmware:
        _ws_device_info["firmware"] = firmware
    _ws_device_info["device_ip"] = device_ip
    _ws_device_info.setdefault("state", "")
    _ws_device_info.setdefault("battery", -1)
    _ws_device_info.setdefault("brightness", -1)


def ws_update_device_state(state: str = "", battery: int = -1, brightness: int = -1, ota_progress: int = -1) -> None:
    global _ws_device_info, _ota_state, _ota_progress
    if state:
        _ws_device_info["state"] = state
    _ws_device_info["battery"] = battery
    _ws_device_info["brightness"] = brightness
    if ota_progress >= 0:
        _ws_device_info["ota_progress"] = ota_progress
        _ota_progress = ota_progress
        _ota_state = "streaming"
    if state == "done" and _ota_state == "streaming":
        _ota_state = "complete"
    elif state == "error" and _ota_state == "streaming":
        _ota_state = "error"


def ws_device_disconnected(ws=None) -> None:
    global _ws_connections, _ws_device_info, _ws_ref
    if ws is None or ws is _ws_ref:
        _ws_connections = 0
        _ws_device_info = {}
        _ws_ref = None
    else:
        _ws_connections = max(0, _ws_connections - 1)


async def handle_config_page(request: web.Request) -> web.Response:
    local_ip = _get_local_ip()
    html = CONFIG_PAGE_HTML.replace("{{HOST}}", local_ip)
    return web.Response(text=html, content_type="text/html")


async def handle_brightness_api(request: web.Request) -> web.Response:
    data = await request.json()
    value = int(data.get("value", 128))
    value = max(0, min(255, value))

    sent = False
    if serial_bridge.connected:
        loop = asyncio.get_event_loop()
        sent = await loop.run_in_executor(None, serial_bridge.send_brightness, value)
    elif _ws_ref is not None:
        try:
            await _ws_ref.send(json.dumps({"type": "brightness", "value": value}, separators=(",", ":")))
            sent = True
        except Exception:
            pass

    return web.json_response({"status": "ok", "value": value, "sent": sent})


async def handle_device_config_api(request: web.Request) -> web.Response:
    data = await request.json()
    config = {
        "brightness": max(0, min(255, int(data.get("brightness", 64)))),
        "low_battery_percent": max(1, min(100, int(data.get("low_battery_percent", 15)))),
        "light_sleep_timeout_ms": max(1000, min(3600000, int(data.get("light_sleep_timeout_ms", 10000)))),
        "screen_off_timeout_ms": max(1000, min(3600000, int(data.get("screen_off_timeout_ms", 30000)))),
        "default_frame_ms": max(50, min(2000, int(data.get("default_frame_ms", 250)))),
        "listen_frame_ms": max(50, min(2000, int(data.get("listen_frame_ms", 100)))),
        "sleep_frame_ms": max(50, min(5000, int(data.get("sleep_frame_ms", 500)))),
    }
    request.app["device_config"] = config

    sent = False
    if serial_bridge.connected:
        loop = asyncio.get_event_loop()
        sent = await loop.run_in_executor(None, serial_bridge.send_device_config, config)
    elif _ws_ref is not None:
        try:
            await _ws_ref.send(json.dumps({"type": "device_config", **config}, separators=(",", ":")))
            sent = True
        except Exception:
            pass

    return web.json_response({"status": "ok", "sent": sent, "config": config})


async def handle_claude_permission_prompt_api(request: web.Request) -> web.Response:
    sent = False
    transport = "none"
    if _ws_ref is not None:
        try:
            await _ws_ref.send(json.dumps({"type": "playback", "name": "permission_prompt"}, separators=(",", ":")))
            sent = True
            transport = "websocket"
        except Exception as exc:
            serial_bridge.last_error = f"websocket playback send failed: {exc}"
            ws_device_disconnected(_ws_ref)
    elif serial_bridge.connected:
        loop = asyncio.get_event_loop()
        sent = await loop.run_in_executor(None, serial_bridge.send_playback, "permission_prompt")
        if sent:
            transport = "serial"

    print(f"[claude] permission prompt playback sent={sent} transport={transport}")
    return web.json_response({"status": "ok", "sent": sent, "transport": transport})


async def handle_ota_api(request: web.Request) -> web.Response:
    global _ota_state, _ota_progress, _ota_error

    if _ws_ref is None:
        return web.json_response({"status": "error", "message": "No WebSocket device connected"}, status=400)
    if _ota_state in ("uploading", "streaming"):
        return web.json_response({"status": "error", "message": "OTA already in progress"}, status=409)

    reader = await request.multipart()
    firmware = None
    while True:
        part = await reader.next()
        if part is None:
            break
        if part.name == "firmware":
            firmware = await part.read()
            break

    if not firmware:
        return web.json_response({"status": "error", "message": "Missing firmware file"}, status=400)

    version = request.query.get("version", "0.0.0")
    sha256 = hashlib.sha256(firmware).hexdigest()
    _ota_state = "streaming"
    _ota_progress = 0
    _ota_error = ""

    try:
        await _ws_ref.send(json.dumps({
            "type": "ota_begin",
            "size": len(firmware),
            "sha256": sha256,
            "version": version,
        }, separators=(",", ":")))

        chunk_size = 4096
        for offset in range(0, len(firmware), chunk_size):
            chunk = firmware[offset:offset + chunk_size]
            await _ws_ref.send(json.dumps({
                "type": "ota_chunk",
                "offset": offset,
                "bytes": len(chunk),
            }, separators=(",", ":")))
            await _ws_ref.send(chunk)
            _ota_progress = ((offset + len(chunk)) * 100) // len(firmware)
            await asyncio.sleep(0)

        await _ws_ref.send(json.dumps({"type": "ota_end"}, separators=(",", ":")))
        return web.json_response({
            "status": "ok",
            "size": len(firmware),
            "sha256": sha256,
            "message": "OTA firmware streamed to device",
        })
    except Exception as exc:
        _ota_state = "error"
        _ota_error = str(exc)
        try:
            await _ws_ref.send(json.dumps({"type": "ota_abort"}, separators=(",", ":")))
        except Exception:
            pass
        return web.json_response({"status": "error", "message": str(exc)}, status=500)


async def handle_ota_status_api(request: web.Request) -> web.Response:
    return web.json_response({
        "state": _ota_state,
        "progress": _ota_progress,
        "error": _ota_error,
    })


async def handle_config_api(request: web.Request) -> web.Response:
    data = await request.json()
    app = request.app

    # Store config
    app["config"] = {
        "ssid": data.get("ssid", ""),
        "password": data.get("password", ""),
        "host": data.get("host", ""),
        "port": int(data.get("port", 8765)),
    }

    # Try pushing to device via serial
    pushed = False
    if serial_bridge.connected:
        loop = asyncio.get_event_loop()
        pushed = await loop.run_in_executor(None, serial_bridge.send_config, app["config"])

    if pushed:
        msg = "Config pushed to device! Device will reboot and connect to WiFi."
    else:
        msg = "Config saved. Connect device via USB or WiFi to apply."

    return web.json_response({"status": "ok", "pushed": pushed, "message": msg})


async def handle_status_api(request: web.Request) -> web.Response:
    bridge_status = serial_bridge.get_status()
    # Import mode from server module.
    try:
        from stick_voice_helper.server import get_mode
        current_mode = get_mode()
    except ImportError:
        current_mode = "unknown"
    return web.json_response({
        "local_ip": _get_local_ip(),
        "mode": current_mode,
        "config": request.app.get("config", {}),
        "device_config": request.app.get("device_config", {}),
        "ws_connections": _ws_connections,
        "ws_device_info": _ws_device_info,
        "ota": {
            "state": _ota_state,
            "progress": _ota_progress,
            "error": _ota_error,
        },
        **bridge_status,
    })


async def handle_mode_api(request: web.Request) -> web.Response:
    """GET returns current mode; POST switches mode."""
    try:
        from stick_voice_helper.server import get_mode, set_mode
    except ImportError:
        return web.json_response({"status": "error", "message": "server module not available"}, status=500)

    if request.method == "POST":
        data = await request.json()
        new_mode = data.get("mode", "")
        if new_mode not in ("serial", "websocket"):
            return web.json_response(
                {"status": "error", "message": "mode must be 'serial' or 'websocket'"},
                status=400,
            )
        set_mode(new_mode)
        print(f"[config] mode switched to {new_mode}")

    return web.json_response({"status": "ok", "mode": get_mode()})


CONFIG_PAGE_HTML = """<!DOCTYPE html>
<html>
<head><title>StickS3 Voice Bot</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
  :root {
    --parchment: #f5f4ed;
    --ivory: #faf9f5;
    --near-black: #141413;
    --charcoal: #4d4c48;
    --olive: #5e5d59;
    --stone: #87867f;
    --sand: #e8e6dc;
    --border-cream: #f0eee6;
    --border-warm: #e8e6dc;
    --ring: #d1cfc5;
    --terracotta: #6f8f6a;
    --coral: #7f9f78;
    --error: #b53333;
    --ok: #6f8f6a;
    --warn: #b7833a;
    --focus: #3898ec;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body { font-family: "Anthropic Sans", -apple-system, BlinkMacSystemFont, "Segoe UI", system-ui, sans-serif;
         max-width: 520px; margin: 0 auto; padding: 28px 20px 40px;
         background: var(--parchment); color: var(--near-black); }
  .page-head { margin: 4px 0 22px; }
  .eyebrow { color: var(--ok); font-size: 11px; letter-spacing: 0.5px;
             text-transform: uppercase; margin-bottom: 6px; }
  h1 { font-family: "Anthropic Serif", Georgia, serif; font-size: 34px; font-weight: 500;
       line-height: 1.12; letter-spacing: -0.2px; color: var(--near-black); }
  .subtitle { margin-top: 8px; color: var(--olive); font-size: 15px; line-height: 1.55; }

  .card { background: var(--ivory); border: 1px solid var(--border-cream); border-radius: 18px;
          padding: 22px; margin-bottom: 16px;
          box-shadow: rgba(0,0,0,0.05) 0px 4px 24px, var(--ring) 0px 0px 0px 1px; }
  .card-title { font-size: 11px; font-weight: 500; color: var(--stone); text-transform: uppercase;
                letter-spacing: 0.5px; margin-bottom: 14px; }

  .hero { text-align: center; padding: 26px 22px 24px; }
  .dot { width: 10px; height: 10px; border-radius: 50%; display: inline-block;
         margin-right: 7px; vertical-align: middle; box-shadow: currentColor 0 0 0 3px; }
  .dot-off { background: var(--stone); color: rgba(135,134,127,0.14); }
  .dot-ok { background: var(--ok); color: rgba(111,143,106,0.16); animation: pulse 2.2s infinite; }
  .dot-busy { background: var(--terracotta); color: rgba(201,100,66,0.18); animation: pulse 1.2s infinite; }
  .dot-err { background: var(--error); color: rgba(181,51,51,0.16); }
  @keyframes pulse { 0%,100% { opacity: 1; } 50% { opacity: 0.45; } }


  .conn-label { font-size: 14px; font-weight: 500; color: var(--charcoal); }
  .conn-detail { font-size: 12px; color: var(--stone); margin-top: 6px; }

  .state-big { font-family: "Anthropic Serif", Georgia, serif; font-size: 34px; font-weight: 500;
               line-height: 1.1; margin: 18px 0 4px; }
  .state-label { font-size: 11px; letter-spacing: 0.5px; text-transform: uppercase; color: var(--stone); }

  .bat-row { display: flex; align-items: center; gap: 10px; margin-top: 18px; justify-content: center; }
  .bat-bar-bg { width: 132px; height: 7px; background: var(--sand); border-radius: 999px; overflow: hidden;
                box-shadow: inset rgba(20,20,19,0.08) 0 0 0 1px; }
  .bat-bar-fill { height: 100%; border-radius: 999px; transition: width 0.5s; }
  .bat-text { font-size: 13px; font-weight: 500; min-width: 42px; color: var(--olive); }

  .bright-row { display: flex; align-items: center; gap: 10px; margin-top: 16px; justify-content: center; }
  .bright-icon { font-size: 12px; color: var(--stone); text-transform: uppercase; letter-spacing: 0.5px; }
  .bright-slider { -webkit-appearance: none; width: 132px; height: 7px; background: var(--sand);
                   border-radius: 999px; outline: none; box-shadow: inset rgba(20,20,19,0.08) 0 0 0 1px; }
  .bright-slider::-webkit-slider-thumb { -webkit-appearance: none; width: 19px; height: 19px;
                   border-radius: 50%; background: var(--terracotta); cursor: pointer;
                   box-shadow: var(--terracotta) 0 0 0 1px, rgba(0,0,0,0.08) 0 2px 8px; }
  .bright-slider:focus::-webkit-slider-thumb { box-shadow: var(--focus) 0 0 0 3px; }
  .bright-val { font-size: 13px; font-weight: 500; min-width: 36px; text-align: right; color: var(--olive); }

  .info-row { display: flex; justify-content: space-between; gap: 16px; font-size: 14px;
              color: var(--olive); padding: 10px 0; border-top: 1px solid var(--border-cream); }
  .info-row:first-child { border-top: none; }
  .info-row strong { color: var(--near-black); font-weight: 500; }

  .form-title { font-family: "Anthropic Serif", Georgia, serif; font-size: 24px; font-weight: 500;
                line-height: 1.2; margin-bottom: 14px; }
  label { display: block; margin-top: 14px; font-weight: 500; font-size: 13px; color: var(--olive); }
  input { width: 100%; padding: 11px 12px; margin-top: 5px; border: 1px solid var(--border-warm);
          border-radius: 12px; font-size: 15px; color: var(--near-black); background: #ffffff;
          box-shadow: var(--border-cream) 0 0 0 1px; }
  input:focus { outline: none; border-color: var(--focus); box-shadow: var(--focus) 0 0 0 2px; }
  button { margin-top: 22px; padding: 13px 16px; background: var(--terracotta); color: var(--ivory);
           border: none; border-radius: 12px; cursor: pointer; font-size: 15px; font-weight: 500;
           width: 100%; box-shadow: var(--terracotta) 0 0 0 1px; }
  button:hover { background: var(--coral); }
  button:disabled { background: var(--sand); color: var(--stone); cursor: not-allowed;
                    box-shadow: var(--ring) 0 0 0 1px; }
  .result { margin-top: 12px; padding: 11px 14px; border-radius: 12px; font-size: 13px; line-height: 1.45; }
  .result-ok { background: #edf3e8; color: #496846; box-shadow: #d8e4d2 0 0 0 1px; }
  .result-info { background: #f0eee6; color: var(--olive); box-shadow: var(--border-warm) 0 0 0 1px; }
  .result-err { background: #f4e5df; color: var(--error); box-shadow: #e7c4b8 0 0 0 1px; }
  code { background: var(--sand); color: var(--charcoal); padding: 2px 6px; border-radius: 6px;
         font-size: 12px; font-family: "Anthropic Mono", ui-monospace, SFMono-Regular, Menlo, monospace; }
</style></head>
<body>

<header class="page-head">
  <div class="eyebrow">StickS3 Voice Bot</div>
  <h1>Device dashboard</h1>
  <p class="subtitle">Monitor connection, battery, brightness, and WiFi configuration from one warm little console.</p>
</header>

<!-- Status Card -->
<div class="card hero" id="statusCard">
  <div id="connLine"><span class="dot dot-off"></span><span class="conn-label">Checking...</span></div>
  <div class="conn-detail" id="connDetail"></div>
  <div class="state-big" id="stateBig" style="color:#86868b">--</div>
  <div class="state-label" id="stateLabel">Device State</div>
  <div class="bat-row" id="batRow" style="display:none">
    <div class="bat-bar-bg"><div class="bat-bar-fill" id="batFill"></div></div>
    <div class="bat-text" id="batText">--%</div>
  </div>
  <div class="bright-row" id="brightRow" style="display:none">
    <span class="bright-icon" id="brightIcon">☀</span>
    <input type="range" class="bright-slider" id="brightSlider" min="0" max="255" value="64">
    <span class="bright-val" id="brightVal">--</span>
  </div>
</div>

<!-- Device Info Card -->
<div class="card" id="infoCard" style="display:none">
  <div class="card-title">Device Info</div>
  <div id="infoRows"></div>
</div>

<!-- Device Settings Card -->
<div class="card">
  <div class="form-title">Device Settings</div>
  <label>Low Battery Threshold (%)<input id="lowBattery" type="number" min="1" max="100" value="15"></label>
  <label>Idle to Sleep (ms)<input id="sleepTimeout" type="number" min="1000" max="3600000" value="10000"></label>
  <label>Sleep to Screen Off (ms)<input id="screenOffTimeout" type="number" min="1000" max="3600000" value="30000"></label>
  <label>Default Animation Frame (ms)<input id="defaultFrame" type="number" min="50" max="2000" value="250"></label>
  <label>Listen Animation Frame (ms)<input id="listenFrame" type="number" min="50" max="2000" value="100"></label>
  <label>Sleep Animation Frame (ms)<input id="sleepFrame" type="number" min="50" max="5000" value="500"></label>
  <button id="settingsBtn" onclick="saveDeviceSettings()">Save Device Settings</button>
  <div id="settingsResult"></div>
</div>

<!-- OTA Firmware Update Card -->
<div class="card">
  <div class="form-title">Firmware Update</div>
  <label>Firmware Binary (.bin)<input id="firmwareFile" type="file" accept=".bin"></label>
  <label>Version (optional)<input id="fwVersion" placeholder="0.0.2"></label>
  <button id="otaBtn" onclick="startOta()">Upload & Flash</button>
  <div id="otaProgress" style="display:none; margin-top:14px;">
    <div class="bat-bar-bg" style="width:100%"><div class="bat-bar-fill" id="otaFill" style="width:0%"></div></div>
    <div style="text-align:center; margin-top:8px; font-size:13px; color:var(--olive);" id="otaStatus">Idle</div>
  </div>
  <div id="otaResult"></div>
</div>

<!-- Config Card -->
<div class="card">
  <div class="form-title">WiFi Configuration</div>
  <label>WiFi SSID<input id="ssid" placeholder="YourWiFiNetwork"></label>
  <label>WiFi Password<input id="pass" type="password" placeholder="password"></label>
  <label>Server Host (this Mac)<input id="host" value="{{HOST}}"></label>
  <label>WebSocket Port<input id="port" type="number" value="8765"></label>
  <button id="btn" onclick="saveConfig()">Save & Push to Device</button>
  <div id="result"></div>
</div>

<script>
let serialConnected = false;
const STATE_COLORS = {
  ready: '#6f8f6a', recording: '#c96442', transcribing: '#b7833a',
  processing: '#b7833a', sending: '#c96442', done: '#6f8f6a',
  error: '#b53333', config_saved: '#6f8f6a', connected: '#6f8f6a',
  sleep: '#87867f', screen_off: '#54524d', charging: '#6f8f6a', lowbat: '#b53333',
  wifi_connecting: '#b7833a', wifi_connected: '#6f8f6a', wifi_ready: '#6f8f6a',
  fail: '#b53333', yes: '#6f8f6a', no: '#b53333',
  sending: '#c96442', wait: '#87867f', update: '#c96442',
};
const STATE_LABELS = {
  ready: 'Ready', recording: 'Recording', transcribing: 'Transcribing',
  processing: 'Processing', sending: 'Sending', done: 'Done',
  error: 'Error', config_saved: 'Config Saved', connected: 'Connected',
  sleep: 'Sleep', screen_off: 'Screen Off', charging: 'Charging', lowbat: 'Low Battery',
  wifi_connecting: 'WiFi Connecting', wifi_connected: 'WiFi Connected', wifi_ready: 'WiFi Ready',
  fail: 'Failed', yes: 'Yes', no: 'No', wait: 'Wait', update: 'Update',
};

function updateStatus(d) {
  const connLine = document.getElementById('connLine');
  const connDetail = document.getElementById('connDetail');
  const stateBig = document.getElementById('stateBig');
  const batRow = document.getElementById('batRow');
  const batFill = document.getElementById('batFill');
  const batText = document.getElementById('batText');
  const infoCard = document.getElementById('infoCard');
  const infoRows = document.getElementById('infoRows');

  // Collect info from both transports
  const serialOk = d.serial_connected;
  const wsOk = d.ws_connections > 0 && d.ws_device_info && d.ws_device_info.device_ip;
  const connected = serialOk || wsOk;

  // State — prefer WS (it has real-time device state), fall back to serial
  let state = '', battery = -1, brightness = -1, name = '', fw = '';
  if (wsOk) {
    name = d.ws_device_info.device_name || '';
    fw = d.ws_device_info.firmware || '';
    state = d.ws_device_info.state || '';
    battery = d.ws_device_info.battery ?? -1;
    brightness = d.ws_device_info.brightness ?? -1;
  } else if (serialOk) {
    name = d.device_name || '';
    fw = d.device_fw || '';
    state = d.device_state || '';
    battery = d.battery ?? -1;
    brightness = d.brightness ?? -1;
  }

  serialConnected = serialOk;
  document.getElementById('btn').textContent = serialOk ? "Save & Push to Device" : "Save Configuration";

  // Connection line — show all active transports
  const conns = [];
  if (serialOk) conns.push('USB Serial');
  if (wsOk) conns.push('WiFi');
  if (conns.length) {
    const dotClass = (state === 'recording' || state === 'processing') ? 'dot-busy' : 'dot-ok';
    connLine.innerHTML = '<span class="dot ' + dotClass + '"></span><span class="conn-label">' + conns.join(' + ') + '</span>';
    connDetail.textContent = 'Connected';
  } else {
    connLine.innerHTML = '<span class="dot dot-off"></span><span class="conn-label">Disconnected</span>';
    connDetail.textContent = 'Plug in via USB or configure WiFi';
  }

  // State
  const color = STATE_COLORS[state] || '#86868b';
  const label = STATE_LABELS[state] || state || '--';
  stateBig.textContent = label;
  stateBig.style.color = connected ? color : '#86868b';

  // Battery
  if (battery >= 0) {
    batRow.style.display = 'flex';
    const bColor = battery < 15 ? '#b53333' : battery < 40 ? '#b7833a' : '#6f8f6a';
    batFill.style.width = battery + '%';
    batFill.style.background = bColor;
    batText.textContent = battery + '%';
    batText.style.color = bColor;
  } else {
    batRow.style.display = 'none';
  }

  // Brightness
  const brightRow = document.getElementById('brightRow');
  const brightSlider = document.getElementById('brightSlider');
  const brightVal = document.getElementById('brightVal');
  if (brightness >= 0) {
    brightRow.style.display = 'flex';
    if (!brightSlider._dragging) {
      brightSlider.value = brightness;
      brightVal.textContent = Math.round(brightness / 255 * 100) + '%';
    }
  } else {
    brightRow.style.display = 'none';
  }

  // Info card — show all available info from both connections
  let rows = '';
  if (name) rows += '<div class="info-row"><span>Device</span><strong>' + name + '</strong></div>';
  if (fw) rows += '<div class="info-row"><span>Firmware</span><code>' + fw + '</code></div>';
  if (wsOk && d.ws_device_info.device_ip) rows += '<div class="info-row"><span>Device IP</span><code>' + d.ws_device_info.device_ip + '</code></div>';
  if (serialOk && d.serial_port) rows += '<div class="info-row"><span>USB Port</span><code>' + d.serial_port + '</code></div>';
  if (d.local_ip) rows += '<div class="info-row"><span>Mac IP</span><code>' + d.local_ip + '</code></div>';
  if (rows) {
    infoCard.style.display = 'block';
    infoRows.innerHTML = rows;
  } else {
    infoCard.style.display = 'none';
  }
}

async function checkStatus() {
  try {
    const r = await fetch("/api/status");
    const d = await r.json();
    document.getElementById("host").value = d.local_ip || "{{HOST}}";
    const cfg = d.device_config || {};
    if (cfg.low_battery_percent) document.getElementById('lowBattery').value = cfg.low_battery_percent;
    if (cfg.light_sleep_timeout_ms) document.getElementById('sleepTimeout').value = cfg.light_sleep_timeout_ms;
    if (cfg.screen_off_timeout_ms) document.getElementById('screenOffTimeout').value = cfg.screen_off_timeout_ms;
    if (cfg.default_frame_ms) document.getElementById('defaultFrame').value = cfg.default_frame_ms;
    if (cfg.listen_frame_ms) document.getElementById('listenFrame').value = cfg.listen_frame_ms;
    if (cfg.sleep_frame_ms) document.getElementById('sleepFrame').value = cfg.sleep_frame_ms;
    updateOtaStatus(d.ota || {});
    updateStatus(d);
  } catch(e) {
    document.getElementById('connLine').innerHTML = '<span class="dot dot-err"></span><span class="conn-label">Server Error</span>';
    document.getElementById('connDetail').textContent = 'Cannot reach config server';
    document.getElementById('stateBig').textContent = '--';
    document.getElementById('stateBig').style.color = '#86868b';
  }
}

function updateOtaStatus(ota) {
  const progressDiv = document.getElementById('otaProgress');
  const fill = document.getElementById('otaFill');
  const status = document.getElementById('otaStatus');
  if (!ota || ota.state === 'idle') return;
  progressDiv.style.display = 'block';
  fill.style.width = (ota.progress || 0) + '%';
  fill.style.background = ota.state === 'error' ? '#b53333' : '#6f8f6a';
  status.textContent = ota.state + ' ' + (ota.progress || 0) + '%';
}

async function startOta() {
  const file = document.getElementById('firmwareFile').files[0];
  const result = document.getElementById('otaResult');
  if (!file) {
    result.className = 'result result-err';
    result.textContent = 'Select a firmware.bin file first.';
    return;
  }

  const btn = document.getElementById('otaBtn');
  const progressDiv = document.getElementById('otaProgress');
  const fill = document.getElementById('otaFill');
  const status = document.getElementById('otaStatus');
  const version = document.getElementById('fwVersion').value || '0.0.0';
  const formData = new FormData();
  formData.append('firmware', file);

  btn.disabled = true;
  btn.textContent = 'Uploading...';
  progressDiv.style.display = 'block';
  fill.style.width = '0%';
  status.textContent = 'Uploading firmware...';
  result.textContent = '';

  try {
    const r = await fetch('/api/ota?version=' + encodeURIComponent(version), { method: 'POST', body: formData });
    const d = await r.json();
    result.className = d.status === 'ok' ? 'result result-ok' : 'result result-err';
    result.textContent = d.message || (d.status === 'ok' ? 'OTA started.' : 'OTA failed.');
  } catch(e) {
    result.className = 'result result-err';
    result.textContent = 'Firmware upload failed.';
  }
  btn.disabled = false;
  btn.textContent = 'Upload & Flash';
}

async function saveDeviceSettings() {
  const body = {
    brightness: parseInt(document.getElementById('brightSlider').value || '64'),
    low_battery_percent: parseInt(document.getElementById('lowBattery').value),
    light_sleep_timeout_ms: parseInt(document.getElementById('sleepTimeout').value),
    screen_off_timeout_ms: parseInt(document.getElementById('screenOffTimeout').value),
    default_frame_ms: parseInt(document.getElementById('defaultFrame').value),
    listen_frame_ms: parseInt(document.getElementById('listenFrame').value),
    sleep_frame_ms: parseInt(document.getElementById('sleepFrame').value),
  };
  const btn = document.getElementById('settingsBtn');
  btn.disabled = true; btn.textContent = 'Sending...';
  try {
    const r = await fetch('/api/device-config', { method: 'POST',
      headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body) });
    const d = await r.json();
    const el = document.getElementById('settingsResult');
    el.className = d.sent ? 'result result-ok' : 'result result-info';
    el.textContent = d.sent ? 'Device settings applied.' : 'Settings saved in web server; connect a device to apply.';
  } catch(e) {
    const el = document.getElementById('settingsResult');
    el.className = 'result result-err'; el.textContent = 'Failed to save device settings.';
  }
  btn.disabled = false; btn.textContent = 'Save Device Settings';
}

async function saveConfig() {
  const body = {
    ssid: document.getElementById("ssid").value,
    password: document.getElementById("pass").value,
    host: document.getElementById("host").value,
    port: document.getElementById("port").value,
  };
  if (!body.ssid) {
    const el = document.getElementById("result");
    el.className = "result result-err"; el.textContent = "WiFi SSID is required.";
    return;
  }
  const btn = document.getElementById("btn");
  btn.disabled = true; btn.textContent = "Sending...";
  try {
    const r = await fetch("/api/config", { method: "POST",
      headers: {"Content-Type": "application/json"}, body: JSON.stringify(body) });
    const d = await r.json();
    const el = document.getElementById("result");
    el.className = d.pushed ? "result result-ok" : "result result-info";
    el.textContent = d.message;
  } catch(e) {
    const el = document.getElementById("result");
    el.className = "result result-err"; el.textContent = "Failed to save config.";
  }
  btn.disabled = false;
  btn.textContent = serialConnected ? "Save & Push to Device" : "Save Configuration";
}

// Brightness slider
const brightSlider = document.getElementById('brightSlider');
let _brightTimer = null;
brightSlider.addEventListener('input', function() {
  document.getElementById('brightVal').textContent = Math.round(this.value / 255 * 100) + '%';
  brightSlider._dragging = true;
  clearTimeout(_brightTimer);
  _brightTimer = setTimeout(() => {
    brightSlider._dragging = false;
    fetch('/api/brightness', { method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({value: parseInt(brightSlider.value)})
    });
  }, 300);
});

checkStatus();
setInterval(checkStatus, 2000);
</script>
</body></html>"""


async def start_config_server(host: str = "0.0.0.0", port: int = 8080) -> None:
    """Start the HTTP config server. Runs forever until cancelled."""
    app = web.Application()
    app["config"] = {}
    app.router.add_get("/config", handle_config_page)
    app.router.add_get("/api/status", handle_status_api)
    app.router.add_post("/api/config", handle_config_api)
    app.router.add_post("/api/device-config", handle_device_config_api)
    app.router.add_post("/api/brightness", handle_brightness_api)
    app.router.add_post("/claude/permission-prompt", handle_claude_permission_prompt_api)
    app.router.add_post("/api/ota", handle_ota_api)
    app.router.add_get("/api/ota/status", handle_ota_status_api)
    app.router.add_get("/api/mode", handle_mode_api)
    app.router.add_post("/api/mode", handle_mode_api)
    runner = web.AppRunner(app)
    await runner.setup()
    site = web.TCPSite(runner, host, port)
    await site.start()
    print(f"Config page: http://localhost:{port}/config")
    # Keep running until cancelled
    await asyncio.Event().wait()
