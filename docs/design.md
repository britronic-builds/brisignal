# Design of the library

BriSignal is a standalone Arduino library (ESP32) for the LEGO Wireless Protocol 3. The
namespace is `lwp3`, after the protocol. License: GPL-3.0.

## Goals

- Several hubs and remote controls at the same time.
- Devices attached to a hub are detected automatically (Attached I/O); there are no fixed
  port numbers.
- Nothing blocks: no `delay()`, every sequence is a state machine, results arrive through
  callbacks.
- A protocol codec without BLE or Arduino dependencies, completely covered by host tests.
- Usable in the Arduino IDE and in PlatformIO, with examples that are easy to follow.

Not goals of the first version: hub emulation, UART ports (LEGO devices wired directly to
the ESP32), Power Functions (infrared), firmware updates of hubs.

## Layers

```
 examples/            Arduino sketches
 ───────────────────────────────────────────────────────────
 devices/   BasicMotor, Light, RgbLight, ColorDistanceSensor,
            RemoteButtons, VoltageSensor          (typed)
 hub/       Hub, Port, HubManager, Scanner         (state, sequences)
 debug/     messages as text                       (output only)
 ───────────────────────────────────────────────────────────
 protocol/  message encoders and decoders, advertising parser,
            constants                              (plain C++)
 transport/ Transport (interface)
            ├─ NimbleTransport   (ESP32)
            └─ FakeTransport     (tests)
```

`Transport` reports events through the interface `TransportListener` (scan result, end of
a scan, connection state, notification), and only from within `Transport::update()`.
Connections are addressed by a `ConnectionId`. The state `Connected` means that the
characteristic was found and notifications are enabled. `FakeTransport` is not part of
`BriSignal.h`; tests include it as `<transport/FakeTransport.h>`.

There is only one `NimbleTransport` (`NimbleTransport::instance()`), because there is only
one BLE stack. The callbacks of NimBLE put their data into a FreeRTOS queue, which
`update()` empties. In NimBLE-Arduino, looking up the characteristic and enabling
notifications block; a separate task therefore sets up the connections one after the other.
Because the hub sends its Attached I/O messages immediately afterwards, the connection
already counts as `Connected` with the first notification. The queue reserves room for
connection events; under overload only notifications are lost (`droppedNotifications()`).

`protocol/`, `hub/` and `debug/` compile on the host. The fake transport replays recorded
or constructed byte sequences, so that connecting, device detection and commands can be
tested without hardware.

## API

```cpp
#include <BriSignal.h>

lwp3::HubManager hubs;

void setup() {
  hubs.begin();                       // initialises NimBLE
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    // adv.kind: HubKind::TwoPortHub, HubKind::Handset, …
    // adv.name, adv.address, adv.rssi, adv.buttonPressed
    if (adv.kind == lwp3::HubKind::TwoPortHub) hubs.connect(adv);
  });
  hubs.onConnected([](lwp3::Hub& hub) {
    hub.onDeviceAttached([](lwp3::Port& port) {
      if (auto* m = port.as<lwp3::BasicMotor>()) m->setPower(50);
    });
  });
  hubs.startScan(10000);              // ms, non-blocking
}

void loop() { hubs.update(); }        // drives all state machines
```

Core classes:

| Class | Task |
|---|---|
| `Scanner` / `Advertisement` | Scans for the LWP service UUID and evaluates the manufacturer data |
| `HubManager` | Owns all `Hub` objects; scanning, connecting, reconnecting |
| `Hub` | Properties (name, battery, firmware, button), actions (switch off), list of ports |
| `Port` | Port ID, device type, mode queries, value subscription, output commands |
| `Device` and device classes | Thin, typed wrappers around `Port`, returned by `port.as<T>()` |

### Behaviour applications can rely on

- Every successful `connect()` is followed by exactly one `onConnected` or
  `onConnectFailed`, every `onConnected` by exactly one `onDisconnected`. After that the
  `Hub` object is reset and reused; its callbacks are cleared.
- `onConnected` is called once name, hub kind, firmware version and battery level have
  been requested. If an answer is missing, the sequence continues after 2 s per request.
- Devices that were reported before `onConnected` are delivered by `onDeviceAttached`
  right after it.
- Only one command is on its way at any time. It ends with the matching answer of the hub,
  with a Generic Error for this command type, after 2 s without an answer, or with the
  disconnection. If a device is unplugged, its commands end with `Detached` before
  `onDeviceDetached` is called. For output commands the first feedback of the port is
  enough, including "in progress"; what follows is reported by `Port::onFeedback`.
- The queue holds 16 commands of at most 20 bytes (one GATT write at the smallest MTU).
  If it is full, the call returns `false`.
- While a connection is being established, the scan pauses and then continues with the
  remaining time. A device is reported once per scan, and again when its button changes.
- Port Value (section 3.26) is read as the value of a single port. Messages with several
  ports, which the documentation allows, can only be split with known value formats.
- `LWP3_MAX_HUBS` is 4; NimBLE-Arduino allows 3 unless configured otherwise (see README).

### Device classes

| Class | Device type | Interface |
|---|---|---|
| `BasicMotor` | `0x0002`, `0x0001` | `setPower(-100..100)`, `stop()`, `brake()`, `power()` |
| `Light` | `0x0008` | `setBrightness(0..100)`, `brightness()` |
| `RgbLight` | `0x0017` | `setColor(Color)`, `setRgb(r, g, b)`, `off()` |
| `ColorDistanceSensor` | `0x0025` | `onColor`, `onDistance`, `color()`, `distance()` in mm |
| `RemoteButtons` | `0x0037`, one per side | `onButton` (Plus, Minus, Stop, Released), `side()`, `button()` |
| `VoltageSensor` | `0x0014` | `onVoltage`, `millivolts()` |

In addition, on `Hub`: `onButton`, `isButtonPressed()`, `onBatteryLevel`, `setName()`,
`switchOff()`.

- The device object lives inside the `Port`, without heap, for as long as the port. A
  `Port` has exactly one; if `T` does not match the device type, `as<T>()` returns
  `nullptr`. Applications can derive their own classes from `Device`.
- The `on…` methods of the sensors, `Hub::onButton` and `Hub::onBatteryLevel` set the
  callback **and** subscribe to the values at the hub. The callback is only called on
  changes.
- Power and light: an older value that is still waiting without a callback is replaced. A
  command takes about 100 ms with a real hub; a slider would otherwise fill the queue and
  a stop would arrive late. Values with a callback are always sent.
- `RgbLight` selects the mode before the value. If the hub refuses it, the value is not
  sent and the callback receives the result of the mode selection.
- `VoltageSensor` and `ColorDistanceSensor` request the first value explicitly, because a
  subscription only reports changes.
- `VoltageSensor` asks the device for its measuring range, because it differs (hub 3893 =
  9600 mV, remote control 3200 = 6400 mV, see the fixtures).
- `RemoteButtons` uses mode 0, which reports only one button per side at a time. The left
  side is the one with the smaller port ID (Legoino).

### Reconnecting

If an established connection is lost, `HubManager` scans for the address and connects
again. A normal `onConnected` follows, possibly with another `Hub` object. A scan lasts
5 s, followed by pauses of 0.5 / 1 / 2 / 5 / 10 / 15 s. A scan started by the application
takes precedence and finds lost hubs as well. Failed attempts are not reported. There is
no search after `Hub::disconnect()`, `forget(address)` or `setAutoReconnect(false)`, but
there is one after `switchOff()`. The addresses do not survive a restart of the ESP32; an
application that wants that stores the address and calls `connect(address)` itself.

### Design rules

- `port.as<T>()` works without RTTI, by the device type ID.
- Unknown device types stay usable through the raw `Port` interface.
- Callbacks are called from `update()`, never from the BLE task.
- Commands are queued per hub (one GATT write after the other); feedback messages
  (section 3.38, "Port Output Command Feedback") are evaluated.
- Identity of a device: its BLE address, plus the hub name the user assigned.

## Codec

- Encoders are free functions `encode…(…, out, capacity)`. They write one complete message
  to the caller's buffer and return its length, or 0 for invalid arguments.
- Decoding takes two steps: `parseMessage()` checks header and length, then
  `decode…(view, out)` per message type. The result is a `DecodeStatus`.
- No dynamic allocation. Variable content is a `ByteView` into the receive buffer and only
  valid as long as that buffer.
- Unknown device types, properties and hub kinds are passed on as numbers. An error is
  only reported if an unknown value determines the format of the message.
- Messages that are too short are rejected; additional bytes within the stated length are
  ignored (later protocol versions).

## Messages covered

| Message | Direction | Purpose |
|---|---|---|
| Hub Properties `0x01` | ↔ | Name, button, firmware, battery, RSSI |
| Hub Actions `0x02` | ↔ | Switch off, disconnect |
| Hub Alerts `0x03` | ↔ | Low voltage, high current |
| Hub Attached I/O `0x04` | ← | Device attached or detached |
| Generic Error `0x05` | ← | Error handling |
| Port Information / Mode Information `0x21`–`0x22`, `0x43`–`0x44` | ↔ | Query the modes of a device |
| Port Input Format Setup `0x41`, Port Value `0x45` | ↔ | Subscribe to sensor values |
| Port Output Command `0x81`, Feedback `0x82` | ↔ | Motor, light, LED |

The numbers follow section 3.3 of the official documentation (LWP 3.1.00). Motor and light
are driven with `WriteDirectModeData` (sub command `0x51`, section 3.34).

## Tests

- **Codec**: every message with example bytes from the official documentation (built from
  the format table where it gives none), round trip encode → decode, malformed and
  truncated input.
- **Hub sequences** with `FakeTransport`: connecting, attach and detach, subscription,
  command queue, disconnection in the middle of a sequence.
- **SelfTest**: the sequence of the example is hardware-independent code and runs on the
  host against simulated devices, also with deliberate faults. The simulation follows the
  documentation; it does not replace a recording of real devices.
- **Recording**: `test/support/Recording.h` reads a self-test report from `test/fixtures/`
  and answers the commands of the library with the bytes of the real devices.
- **Build**: CI compiles all examples for `esp32dev`, `m5stack-core2` and
  `m5stack-cores3`.
- **Hardware**: the example `SelfTest`, see [self-test.md](self-test.md). Byte sequences
  recorded from real devices become test data in the repository.

## Publishing

`library.properties` (Arduino) and `library.json` (PlatformIO), semantic versions, a
changelog, and a README with the trademark notice. The library is to be added to the
Arduino Library Manager with a pull request to `arduino/library-registry`.
