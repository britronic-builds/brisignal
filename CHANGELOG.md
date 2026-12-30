# Changelog

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this
project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Changed

- The library is now called BriSignal and is included with `#include <BriSignal.h>` instead of
  `<LWP3.h>`. The namespace `lwp3` and the macro `LWP3_MAX_HUBS` keep their names, which refer
  to the protocol.
- The library is now licensed under the GPL-3.0 instead of the MIT License, with an additional
  permission for the binary libraries of Espressif, see `NOTICE`.

## [0.1.0] - 2026-12-28

### Added

- Device classes, obtained with `Port::as<T>()`: `BasicMotor`, `Light`, `RgbLight`,
  `ColorDistanceSensor`, `RemoteButtons` and `VoltageSensor`. Applications can add their own by
  deriving from `Device`.
- Fast changes of a motor or light do not pile up: a value that is still waiting is replaced,
  unless it has a callback.
- `HubManager` searches for hubs whose connection was lost and connects to them again, see
  `setAutoReconnect()`, `isReconnecting()` and `forget()`.
- `Hub`: `onButton()`, `isButtonPressed()`, `onBatteryLevel()`, `setName()` and `switchOff()`.
- Examples `TrainBasic`, `TrainWithColorSensor`, `RemoteControlsTrain` and `TwoTrains`.
- `SelfTest` checks the device classes, all buttons of the remote control and the reconnection.
- `keywords.txt` for the Arduino IDE.
- `HubManager`: scans for hubs and remote controls, connects to several at the same time and
  drives everything from `update()`. All callbacks are called from there.
- `Hub`: name, kind, firmware version and battery level, list of attached devices, properties,
  actions and alerts. Commands are queued, sent one after the other and completed by the answer
  of the hub, an error or a timeout.
- `Port`: device type, input format and value callback, `writeDirectModeData()`, feedback and
  mode queries.
- `Scanner` and `Advertisement`: devices found while scanning, including the state of the button.
- `NimbleTransport`: Bluetooth connection with NimBLE-Arduino 2.6.1 or later. The library now
  depends on it.
- `formatMessage()`, `formatHex()` and functions for names, for debug output.
- Examples `ScanAndList`, `RawMotor`, `Sniffer` and `SelfTest`.
- Protocol constants of LWP 3.1.00: message types, hub kinds, hub properties, actions and
  alerts, IO types, error codes, colours.
- Common message header with 1 and 2 byte length encoding.
- Encoders for Hub Properties, Hub Actions, Hub Alerts, Port Information Request, Port Mode
  Information Request, Port Input Format Setup (Single) and Port Output Command
  (`WriteDirectModeData`, `StartPower`).
- Decoders for Hub Properties, Hub Actions, Hub Alerts, Hub Attached I/O, Generic Error, Port
  Information, Port Mode Information, Port Value (Single), Port Input Format (Single) and Port
  Output Command Feedback.
- Parser for the manufacturer data in advertising packets.
- `Transport` interface between protocol and BLE stack, and `FakeTransport` for host tests.

### Changed

- `Transport::connect()` ends a running scan.
- `Port` can no longer be copied.
- Development builds use `platformio/espressif32@8.0.0` (Arduino core 3.3.12) and work with
  PlatformIO Core 6.1.18.
