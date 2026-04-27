# State-aware power throttling design

## Goal

Reduce idle power use without making voice capture feel less responsive.

## Design

`DisplayUi::update()` will choose its redraw interval from the current UI state instead of using one fixed 100 ms interval. Listening remains at 100 ms so mic-level feedback stays responsive. Busy states such as processing, sending, waiting, and WiFi connecting redraw at a moderate rate. Idle states such as ready, connected, WiFi ready, charging, and sleep redraw less often. Screen-off does not redraw.

Battery/status reporting will also use state-aware intervals. Active states keep the existing behavior or skip reporting where they already do today. Idle visible states report less often, and sleep/screen-off states use the longest interval. Low-battery and charging UI updates continue to happen through the same battery check path.

## Validation

Build the firmware with `pio run`. Manually verify Ready, Listening, Processing/Wait, Sleep, and ScreenOff behavior on device, and confirm idle status messages are less frequent while recording remains responsive.
