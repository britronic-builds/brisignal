# Self-test with real devices

The example `SelfTest` checks the library with real LEGO devices. It runs every step
itself, evaluates it itself and prints `PASS`, `FAIL` or `SKIP` per step, on the serial
port and on the display. Nine button presses are left to a person; the display shows in
large letters which button is due.

## Running it

Needed: an M5Stack Core2 with a USB cable, a train hub 88009 with a train motor (any
port), a remote control 88010, and full batteries. It takes about 8 minutes, the last 5 of
them without anyone doing anything.

1. Close the LEGO app on phones and tablets, otherwise the hub may connect there.
2. Lay the train on its side or hold it: **the motor runs forwards for 2 seconds and
   right after that backwards for 2 seconds, at 50 % each.**
3. Connect the Core2 and flash it from the folder of this repository:

   ```sh
   PLATFORMIO_SRC_DIR=examples/SelfTest pio run -e m5stack-core2 -t upload -t monitor
   ```

   Windows PowerShell: run `$env:PLATFORMIO_SRC_DIR="examples/SelfTest"` first, then the
   command from `pio` on.
4. "Press green button: hub AND remote": press the green button of the hub and of the
   remote control briefly (within 2 minutes).
5. Watch for about 40 seconds: the test reads the devices, runs the motor and switches
   the lights of hub and remote control to red, blue and green.
6. The display shows six buttons of the remote control one after the other, for example
   "LEFT side PLUS", with a drawing. Press and release each one once (90 seconds each).
   Hold the remote control with the plus buttons at the top. A wrong button does no harm;
   the display says so.
7. The hub switches itself off. As soon as "PRESS GREEN button of the HUB" appears, press
   its green button once (within 3 minutes). It has to reconnect by itself.
8. Do not touch anything any more: 5 minutes of endurance test, after which the hub
   switches itself off.
9. The top right corner shows "ALL PASSED" or "NOT PASSED". Keep the text from
   `REPORT BEGIN` to `REPORT END`, even if everything is green. Tapping the display or
   sending `r` prints it again.

To repeat: press the reset button of the Core2, then continue from step 4.

Expected are 25 `PASS` and 2 `SKIP` if the colour sensor and the LED light are not
attached.

## What is checked

| Step in the report | Check |
|---|---|
| 1–7 | Hub and remote control are found and connected, their properties and devices are read |
| 8–10, 15 | Assumptions about the protocol: byte order of floats, order of the mode mapping, size of alerts, length field |
| 11 | A sensor value can be subscribed to (voltage) |
| 12, 13, 18 | `BasicMotor`: forwards, stop, backwards, brake; the motor current rises and falls |
| 14 | Both connections hold for 5 minutes |
| 16, 17 | Switching off the hub and disconnecting the remote control are noticed |
| 19 | `RgbLight`: hub and remote control accept the colours. **Whether they light up, only a person can see** |
| 20 | `VoltageSensor`: hub 4.0–10.0 V, remote control 2.5–7.0 V |
| 21, 22 | The button of the hub can be read; the name is changed to "LWP3 test" and restored |
| 23, 24 | All six buttons of the remote control, on the right side, and their release |
| 25 | Hub off and on again: the connection comes back by itself and the motor is found again |
| 26, 27 | Colour sensor 88007 and LED light 88005, `SKIP` if not attached |

The report itself names every step. If step 22 fails or the run is interrupted right
there, the hub may still be called "LWP3 test". The old name is in line 3 of the report
and can be set with the LEGO app.

Not covered: a disconnection without notice (battery removed, out of range). In the test
the hub signs off; otherwise the disconnection is only noticed after the supervision
timeout of the connection.

For troubleshooting, the example `Sniffer` (same command with `examples/Sniffer`) prints
all messages decoded as they arrive.

## Reference results

Two reports of 28 December 2026 are kept in `test/fixtures/` (`selftest-core2-basic.txt` from
an earlier, shorter version of the test and `selftest-core2-devices.txt`), with all raw bytes and with
the Bluetooth addresses replaced. They are test data: `test/support/Recording.h` answers
the commands of the library with the bytes of the real devices.

- Train hub: train motor at port 1, LED at port 50, current at 59, voltage at 60.
- Remote control: buttons at ports 0 and 1, LED at 52, voltage at 59, RSSI at 60.
- Motor current without load: 35 mA idle, 102 mA forwards, 38 mA after the stop, 103 mA
  backwards, 60 mA after braking.
- Voltage: hub 7923 mV, remote control 5488 mV.
- Reconnection: 12 s after it was switched off and on, the hub was connected again.
- Both connections held for 5 minutes; none of 438 messages had a wrong length.

## Building in parallel

Several `pio` runs at the same time need separate `PLATFORMIO_BUILD_DIR` and
`PLATFORMIO_LIBDEPS_DIR`, otherwise they delete each other's build folders. Never build
the same example for several boards at once: the temporary `.ino.cpp` lies in the folder
of the example, and `setup()` and `loop()` are then missing when linking.
