# Screen-off and WiFi power design

## Goal

Reduce power use further after the device reaches screen-off while keeping button wake reliable and WiFi mode stable.

## Design

Screen-off will become less active than light sleep. Button wake remains checked every loop, but shake wake in screen-off is checked less frequently. The screen-off loop delay also increases so the CPU spends less time spinning while the display is off. Light sleep remains more responsive because the display is still dimly visible and the user may interact soon after it starts.

WiFi power saving will use the platform's conservative modem-sleep support by enabling WiFi sleep in station mode. The WebSocket protocol, reconnect interval, send path, and status semantics stay unchanged. If device testing shows worse WebSocket latency or reliability, the WiFi sleep change can be backed out independently.

## Validation

Build the firmware with `pio run`. On device, verify Ready to Sleep to ScreenOff transitions, button wake latency, shake wake latency, and WiFi-mode WebSocket connection, recording, and status feedback.
