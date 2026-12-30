# Research

As of 28 December 2026. Versions and repository states were read directly from the Git
repositories on that day.

## 1. The protocol

LEGO Powered Up uses **Bluetooth Low Energy** with a single GATT service and a single
characteristic (write and notify). The protocol is called *LEGO Wireless Protocol* (LWP)
and is officially documented.

| Item | Value |
|---|---|
| Official documentation | <https://lego.github.io/lego-ble-wireless-protocol-docs/> (source: `github.com/LEGO/lego-ble-wireless-protocol-docs`, MIT license) |
| Current version | **LWP 3.1.00**, published 8 December 2026 |
| Service UUID | `00001623-1212-EFDE-1623-785FEABCD123` |
| Characteristic UUID | `00001624-1212-EFDE-1623-785FEABCD123` |
| Manufacturer ID in the advertising data | `0x0397` |

New in 3.1.00 compared to the long-lived 3.0.00: additional hub properties (battery,
charging, speaker), new hub actions and alerts, motor direction reversal, PID and stall
detection, and error code `0x02` now means NACK instead of MACK. The core that trains need
is unchanged.

### Identifying devices by their advertising data

Byte 5 of the manufacturer data ("System Type and Device Number") identifies the device:

| Value | Device |
|---|---|
| `0x20` | DUPLO train (2018 and 2024) |
| `0x40` | Boost Move Hub |
| `0x41` | 2 Port Hub (City hub 88009, the train hub) |
| `0x42` | 2 Port Handset (remote control 88010) |
| `0x43`–`0x45` | Mario / Luigi / Peach |
| `0x80` | Technic Hub |
| `0x81`–`0x84` | SPIKE Prime, MINDSTORMS, SPIKE Essential, Technic Move Hub |

Byte 4 holds the state of the hub button, which makes "press the button of the hub to
pair it" possible.

### Device types (IO Type ID) that matter for trains

| ID | Device |
|---|---|
| `0x0002` | Train motor 88011 |
| `0x0008` | LED light 88005 |
| `0x0014` / `0x0015` | Voltage / current (inside the hub) |
| `0x0017` | Hub LED (RGB) |
| `0x0025` | Colour and distance sensor 88007 |
| `0x0029`–`0x002C` | DUPLO train: motor, speaker, colour sensor, speedometer |
| `0x0037` / `0x0038` | Remote control: buttons / RSSI |

Compared with the official documentation (section 3.7.4): `0x0002`, `0x0014`, `0x0015`,
`0x0017` and `0x0025` are listed there with the same meaning. `0x0008`, `0x0029`–`0x002C`,
`0x0037` and `0x0038` are missing from the list (which is not complete, according to the
documentation) and are only backed by Legoino (`Lpf2HubConst.h`). The same holds for the
names of the colour numbers: section 3.32.21 only states the range 0–10.

## 2. The train motor has no sensor

The Powered Up train motor **88011 only delivers power**. It has neither a rotation sensor
nor a speed sensor. Only the **DUPLO train base** (10874/10875 and successors) has a
built-in speedometer and colour sensor.

The City hub has two ports: with the motor on one, the other is left for **either** a
sensor **or** a light.

## 3. Existing libraries

| Project | License | State | Assessment |
|---|---|---|---|
| [corneliusmunz/legoino](https://github.com/corneliusmunz/legoino) | MIT | v1.1.0, last commit 10/2022 | The original. Not compatible with NimBLE-Arduino 2.x ([issue #87](https://github.com/corneliusmunz/legoino/issues/87), open since 03/2025). Effectively unmaintained. |
| [pink0D/legoino](https://github.com/pink0D/legoino) | MIT | v2.0.0, last commit 23 December 2026 | Active fork, NimBLE-Arduino ≥ 2.6.0, also BTstack/Bluepad32. Has a transport abstraction. One maintainer, focused on gamepad control. |
| [rbel12b/Lpf2](https://github.com/rbel12b/Lpf2) | **AGPL-3.0** | v2.8.1, 10/2026 | Technically the most extensive (BLE, UART ports, hub and device emulation, device manager). AGPL would force every application under AGPL. |
| [lemio/esp32_PoweredUp](https://github.com/lemio/esp32_PoweredUp) | – | small | WeDo 2.0 and Powered Up, small scope. |
| [Pybricks](https://pybricks.com) | MIT | active | Replaces the hub firmware. Only a source of knowledge here (`pybricks/technical-info`). |
| node-poweredup | MIT | – | JavaScript (Node, Web Bluetooth). A good reference for device modes. |

**Conclusion:** none of them fits as the base of a library that is to be published:
unmaintained, built for another purpose, or unsuitable because of the license. BriSignal is
built from the official documentation, with Legoino (MIT) as a reference.

Known weaknesses of Legoino that this library avoids: hard-wired port numbers, blocking
`delay()` calls, global state, no tests, protocol logic mixed with the BLE stack.

## 4. Platform and dependencies

| Part | Choice | Version on 28 December 2026 |
|---|---|---|
| Build | PlatformIO, framework Arduino | Platform `platformio/espressif32@8.0.0` (Arduino core 3.3.12), works with PlatformIO Core 6.1.18. `pioarduino` 55.03.313 needs Core ≥ 6.2.0 and was ruled out for that reason |
| BLE | [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) | 2.6.1 |
| Display of the example `SelfTest` | [M5Unified](https://github.com/m5stack/M5Unified) | 0.3.2 |

Arduino as the framework suits publishing: the library can go into the Arduino Library
Manager and the PlatformIO registry. NimBLE instead of the Bluedroid stack saves a lot of
RAM and flash.

## 5. Observations with real devices

Measured with the example `SelfTest` on an M5Stack Core2, a train hub 88009 (firmware
1.1.02.0000) with train motor 88011 and a remote control 88010 (firmware 1.0.00.0005):

- **Assumptions confirmed:** floating point values are little endian, the mode mapping
  lists the input side first, hub alerts have 6 bytes, and the length field was always
  right.
- **Remote control:** the button values (plus `0x01`, minus `0xFF`, red `0x7F`) and the
  sides (port 0 = left) are not in the official documentation, only in Legoino. The
  recording in `test/fixtures/` confirms them.
- **Braking draws current:** after `brake()` the motor current stayed at about 57 mA and
  only dropped after a following `stop()`; idle it is 35 mA. To save the batteries, call
  `stop()` after braking if a train is to stand for longer.
- **Battery temperature** (property `0x15`): the documentation says "Milli degC" but gives
  the range 0–40. The unit is therefore open; the library returns the raw value.
- **Four connections on the ESP32-S3:** `-DCONFIG_BT_NIMBLE_MAX_CONNECTIONS=4` has no
  effect there, because `sdkconfig.h` of the Arduino core overrides the value. See "Number
  of connections" in the README.
- **Not measured:** how long a hub stays visible after it is switched on (the longest
  pause of the reconnect search is therefore a short 15 s), and whether the remote control
  switches itself off after a longer time (the connection held for 5 minutes).
- **Not tested for lack of devices:** colour and distance sensor 88007 (follows Legoino)
  and LED light 88005 (assumed to work like motor power).

## Sources

- [LEGO Wireless Protocol 3.1.00](https://lego.github.io/lego-ble-wireless-protocol-docs/) · [source repository](https://github.com/LEGO/lego-ble-wireless-protocol-docs)
- [corneliusmunz/legoino](https://github.com/corneliusmunz/legoino) · [issue #87, NimBLE 2.x](https://github.com/corneliusmunz/legoino/issues/87)
- [pink0D/legoino](https://github.com/pink0D/legoino)
- [rbel12b/Lpf2](https://github.com/rbel12b/Lpf2)
- [lemio/esp32_PoweredUp](https://github.com/lemio/esp32_PoweredUp)
- [h2zero/NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino)
- [Pybricks technical-info (UART protocol)](https://github.com/pybricks/technical-info/blob/master/uart-protocol.md)
- [Racingbrick: Powered Up summary](https://racingbrick.com/lego-powered-up-summary/)
- [RC Brick: motors and sensors](https://rcbrick.com/motors-compatible-with-lego-powered-up-app/)
