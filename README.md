# BriSignal

**English** | [Deutsch](README.de.md)

Arduino and PlatformIO library for controlling LEGO® Powered Up from an ESP32 over
Bluetooth Low Energy (BLE): trains, hubs, motors, lights, sensors and the remote control.

BriSignal speaks the LEGO Wireless Protocol 3 (LWP3) and is built on NimBLE-Arduino 2.x. It
finds hubs, connects to several at once, detects what is attached to them and connects
again on its own after a lost connection.

**Status:** early development. Connecting, device detection, raw commands and values have been
tested with a real 2 Port Hub (88009), train motor (88011) and remote control (88010) on an M5Stack
Core2, as have the classes for these devices and the automatic reconnection. The colour and
distance sensor (88007) and the LED light (88005) were not available; they are implemented from
other sources. See `CHANGELOG.md` for what is available, [`docs/design.md`](docs/design.md) for
the design and [`docs/self-test.md`](docs/self-test.md) for the test with real devices.

LEGO® is a trademark of the LEGO Group of companies which does not sponsor, authorize
or endorse this project.

## Installation

The library needs an ESP32 with Bluetooth LE, the Arduino core 3.x and
[NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) 2.6.1 or later.

**PlatformIO** – add to `platformio.ini`. NimBLE-Arduino is installed automatically:

```ini
[env:my_board]
; Contains the Arduino core 3.3.12. Versions with the Arduino core 2.x do not work.
platform = platformio/espressif32@8.0.0
framework = arduino
board = esp32dev
lib_deps = https://github.com/britronic-builds/brisignal.git
```

**Arduino IDE**

1. *Tools → Board → Boards Manager…*: install *esp32 by Espressif Systems*, version 3.x.
2. *Tools → Manage Libraries…*: install *NimBLE-Arduino*, version 2.6.1 or later. The example
   *SelfTest* also needs *M5Unified*.
3. Download this repository as a ZIP file and select *Sketch → Include Library → Add .ZIP
   Library…*.
4. The examples are listed in *File → Examples → BriSignal*.

## Usage

```cpp
#include <BriSignal.h>

lwp3::HubManager hubs;

void setup() {
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    if (adv.kind == lwp3::HubKind::TwoPortHub) hubs.connect(adv);
  });
  hubs.onConnected([](lwp3::Hub& hub) {
    // hub.name(), hub.batteryLevel(), hub.firmwareVersion(…)
    hub.onDeviceAttached([](lwp3::Port& port) {
      // nullptr if another device is attached to this port
      if (auto* motor = port.as<lwp3::BasicMotor>()) motor->setPower(50);  // percent
    });
  });
  hubs.begin();
  hubs.startScan(10000);  // milliseconds, does not block
}

void loop() { hubs.update(); }
```

- **Nothing blocks**, except `begin()` while the Bluetooth stack starts. `update()` drives
  everything and has to be called often, at least every few milliseconds.
- **Callbacks** are only called from `update()`, so they need no locking. All other methods of the
  library have to be called from the same task.
- **Port numbers** differ between hubs. Use `onDeviceAttached` or `hub.findPort(type)` instead of
  fixed numbers.
- **Commands** return `false` if they cannot be queued. An optional callback reports the result:
  accepted, discarded, refused by the hub, no answer, device removed, or disconnected.
- **Lifetime:** a `Hub&` is valid until `onDisconnected` returns, a `Port&` and its device object
  until `onDeviceDetached` or `onDisconnected` returns.
- **Reconnection:** a hub whose connection is lost, e.g. because it was switched off, is searched
  and connected again. `onConnected` is called as for a new hub, possibly with another `Hub`
  object. The callbacks of the hub were removed when the connection ended, so set them in
  `onConnected`. The search pauses between scans for up to 15 seconds. It does not start after
  `hub.disconnect()`; `hubs.setAutoReconnect(false)` switches it off.
- `connect()` interrupts a scan until the connection is established. The scan then continues for
  the rest of its duration.

### Devices

`port.as<T>()` returns the typed interface of a device, or `nullptr` if the device is of another
type. All commands take an optional `CommandCallback` as last argument and return `false` if they
could not be queued.

**`BasicMotor`** – train motor 88011 and other motors without rotation sensor

| Method | Purpose |
|---|---|
| `setPower(percent)` | -100 to 100, negative = backwards. Larger values are limited |
| `stop()` | Power off, coasts to a halt |
| `brake()` | Stops actively |
| `power()` | Power requested last |

**`Light`** – LED light 88005 (not tested with a real one)

| Method | Purpose |
|---|---|
| `setBrightness(percent)` | 0 to 100 |
| `brightness()` | Brightness requested last |

**`RgbLight`** – light of the hub or remote control

| Method | Purpose |
|---|---|
| `setColor(Color::Green)` | One of the ten colours of the protocol |
| `setRgb(red, green, blue)` | 0 to 255 each |
| `off()` | Light off |

**`ColorDistanceSensor`** – colour and distance sensor 88007 (not tested with a real one)

| Method | Purpose |
|---|---|
| `onColor([](ColorDistanceSensor&, Color) {…})` | Called when the colour changes, `Color::None` = none |
| `onDistance([](ColorDistanceSensor&, int millimeters) {…})` | Called when the distance changes |
| `color()`, `distance()` | Last values, -1 = distance not known yet |

**`RemoteButtons`** – one side of the remote control 88010, which has two of these devices

| Method | Purpose |
|---|---|
| `onButton([](RemoteButtons&, RemoteButton) {…})` | `Plus`, `Minus` or `Stop` when pressed, then `Released`. According to Legoino, it has to be set for both sides |
| `side()` | `RemoteSide::Left` or `Right`, with the plus buttons at the top |
| `button()` | The button pressed at the moment |

**`VoltageSensor`** – battery voltage of the hub or remote control

| Method | Purpose |
|---|---|
| `onVoltage([](VoltageSensor&, int millivolts) {…})` | Called when the voltage changes |
| `millivolts()` | Last value, -1 = not known yet |

**`Hub`** – the hub or remote control itself

| Method | Purpose |
|---|---|
| `name()`, `setName("Train")` | Name stored in the hub, 1 to 14 characters |
| `kind()`, `address()`, `firmwareVersion(…)` | Identification |
| `batteryLevel()`, `onBatteryLevel([](Hub&, int percent) {…})` | Battery in percent |
| `onButton([](Hub&, bool pressed) {…})`, `isButtonPressed()` | The green button |
| `switchOff()` | Switches the hub off |
| `disconnect()` | Ends the connection, the hub is not searched afterwards |
| `port(id)`, `portAt(index)`, `findPort(type)` | Attached devices |

**`HubManager`** – all hubs

| Method | Purpose |
|---|---|
| `begin()`, `update()` | To be called from `setup()` and `loop()` |
| `startScan(ms)`, `stopScan()`, `onDiscovered(…)`, `onScanEnded(…)` | Search for new devices |
| `connect(advertisement)` | Connects to a device |
| `onConnected(…)`, `onConnectFailed(…)`, `onDisconnected(…)` | State of the connections |
| `setAutoReconnect(enable)`, `isReconnecting(address)`, `forget(address)` | Search for lost hubs |
| `hubAt(index)`, `hubCount()` | Connected hubs |

### Other devices

Devices without a class, e.g. of the DUPLO train or motors with rotation sensor, are used with the
methods of `Port`. Values of a sensor are subscribed with `setInputFormat()`:

```cpp
port.onValue([](lwp3::Port& port, const lwp3::ByteView& value) {
  uint16_t raw;
  if (value.getUInt16(0, raw)) Serial.println(raw);
});
port.setInputFormat(0, 10, true);  // mode, smallest change, notify
```

`port.writeDirectModeData(mode, data, size)` writes to a mode of a device. For repeated use, derive
a class from `lwp3::Device`, see `src/devices/BasicMotor.h`.

### Examples

| Example | Purpose |
|---|---|
| `TrainBasic` | Drives a train forwards and backwards, changes the light, uses the button of the hub |
| `RemoteControlsTrain` | Drives a train with the remote control |
| `TrainWithColorSensor` | Train that reacts to coloured tiles |
| `TwoTrains` | Two trains with different speeds |
| `ScanAndList` | Lists all LEGO devices in range |
| `RawMotor` | Runs a motor for two seconds, with raw port commands |
| `Sniffer` | Prints all messages as bytes and decoded, and asks every device for its modes |
| `SelfTest` | Checks the library with a train hub, motor and remote control, for the M5Stack Core2 |
| `CodecDemo` | Encodes and decodes messages without a hub |

### Number of connections

`HubManager` manages up to four hubs (`LWP3_MAX_HUBS`), but NimBLE-Arduino is configured for
**three** connections by default. For a fourth one, NimBLE has to be configured as well. If you
define `LWP3_MAX_HUBS` yourself, the build fails if NimBLE allows fewer connections.

**PlatformIO** – copy [`scripts/nimble_connections.h`](scripts/nimble_connections.h) to your
project and add:

```ini
build_flags =
    -DLWP3_MAX_HUBS=4
    -include scripts/nimble_connections.h
```

On the original ESP32, `-DCONFIG_BT_NIMBLE_MAX_CONNECTIONS=4` is sufficient instead of the second
line. It has no effect on the ESP32-S3 and other chips for which the Arduino core sets this value.

**Arduino IDE** – remove the comment characters in front of this line near the top of
`libraries/NimBLE-Arduino/src/nimconfig.h` and change the number. This has to be repeated after an
update of NimBLE-Arduino:

```cpp
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 4
```

## Encoding and decoding messages

`src/protocol/` is plain C++17 without Arduino or Bluetooth dependencies and does not allocate
memory. Encoders write a complete message to a buffer and return its size, or 0 if an argument
is invalid or the buffer too small:

```cpp
#include <BriSignal.h>

uint8_t message[lwp3::kSmallMessageCapacity];
size_t size = lwp3::encodeStartPower(port, lwp3::Startup::ExecuteImmediately,
                                     lwp3::Completion::CommandFeedback, 50,
                                     message, sizeof(message));
```

Received bytes are parsed in two steps, first the common header, then the content:

```cpp
void onMessage(const uint8_t* data, size_t size) {
  lwp3::MessageView view;
  if (lwp3::parseMessage(data, size, view) != lwp3::DecodeStatus::Ok) return;

  lwp3::AttachedIoMessage io;
  if (view.type == lwp3::MessageType::HubAttachedIo &&
      lwp3::decodeAttachedIo(view, io) == lwp3::DecodeStatus::Ok) {
    // io.portId, io.event, io.ioType
  }
}
```

| Message | Encoder | Decoder |
|---|---|---|
| Hub Properties | `encodeHubProperty`, `encodeSetHubName` | `decodeHubProperty` |
| Hub Actions | `encodeHubAction` | `decodeHubAction` |
| Hub Alerts | `encodeHubAlert` | `decodeHubAlert` |
| Hub Attached I/O | | `decodeAttachedIo` |
| Generic Error | | `decodeGenericError` |
| Port Information | `encodePortInformationRequest` | `decodePortInformation` |
| Port Mode Information | `encodePortModeInformationRequest` | `decodePortModeInformation` |
| Port Input Format | `encodePortInputFormatSetup` | `decodePortInputFormat` |
| Port Value | | `decodePortValue`, `PortValueReader` |
| Port Output Command | `encodeWriteDirectModeData`, `encodeStartPower` | `decodePortFeedback` |
| Advertising data | | `parseManufacturerData` |

`encodeMessage` and `parseMessage` handle the header of any other message. `formatMessage` turns a
message into text for logs. `HubManager::onRawMessage` passes on all messages of the hubs.

## Development

Requires [PlatformIO](https://platformio.org) Core 6.1.18 or later and clang-format 18.

```sh
pio test -e native            # host tests
pio test -e native_sanitize   # host tests with sanitizers (Linux, macOS)
pio run                       # builds CodecDemo for esp32dev, m5stack-core2, m5stack-cores3
PLATFORMIO_SRC_DIR=examples/SelfTest pio run -e m5stack-core2 -t upload -t monitor
```

## Credits

The protocol constants come from the official
[LEGO Wireless Protocol documentation](https://lego.github.io/lego-ble-wireless-protocol-docs/)
3.1.00. A few values that are missing there are taken from
[Legoino](https://github.com/corneliusmunz/legoino) by Cornelius Munz (MIT License), as are the value
formats of the colour and distance sensor and of the remote control. The Bluetooth
connection uses [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (Apache License 2.0).

License: [GPL-3.0](LICENSE), with an additional permission for the binary
libraries of Espressif, see [NOTICE](NOTICE).
