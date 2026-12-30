# Working rules for this repository (BriSignal)

BriSignal is a standalone Arduino library for the LEGO Wireless Protocol 3 (LWP3). It is
part of the BriTronic project and is used by the BriNode firmware, but it knows nothing
about it: no M5Stack, no display, no Wi-Fi.

These rules apply to everyone who changes the repository, people and coding agents alike.

## Read first

1. This file.
2. `docs/design.md`: layers, API, guaranteed behaviour, tests.
3. `docs/research.md` when protocol values or third-party code are involved.

## Ground rules

- **Keep to the scope of the change.** Note anything else you notice in the pull request
  instead of building it.
- **Do not change contracts silently.** The public API is a contract with the applications
  that use the library. A change is described in `docs/design.md` and `CHANGELOG.md` in
  the same commit.
- **Assume that no hardware is available.**
  - Logic belongs into hardware-independent code with host tests (`pio test -e native`).
  - Hardware-related code has to **compile** for all target boards (`pio run`).
  - What can only be checked with a real device becomes a step of the example `SelfTest`,
    which runs the step itself, evaluates it itself (for example: the motor current rises,
    the hub answers) and prints `PASS` or `FAIL` per step. Never claim that something was
    tested on a device unless a self-test report shows it.
- **Prove protocol knowledge.** Byte values of the LEGO protocol come from the official
  documentation (see `docs/research.md`), not from memory. State the section number as a
  comment in the code. Never hard-wire port numbers; read them from the "Hub Attached I/O"
  messages of the hub.
- **Third-party code.** Legoino (MIT) may be used as a reference and copied with
  attribution. `rbel12b/Lpf2` is AGPL-3.0: reading is fine, copying code is not.
- **No personal data.** No real names, e-mail addresses, Bluetooth addresses, host names
  or paths of a developer machine in code, tests, fixtures or documentation.

## Conventions

| Topic | Rule |
|---|---|
| Language | English everywhere: code, comments, documentation, commit messages, changelog. |
| Build | PlatformIO, framework Arduino (ESP32). The library also has to build in the Arduino IDE. |
| C++ | C++17, no exceptions, no RTTI, no dynamic allocation in callbacks or ISRs, no `delay()`. |
| Formatting | `clang-format` with the configuration of the repository. |
| Tests | Unity (PlatformIO environment `native`). |
| Commits | Imperative, prefixed with the area: `lwp3: decode hub attached io`. |

## Before a pull request

1. Host tests and builds are green, the code is formatted.
2. Documentation that the change makes outdated is corrected in the same pull request.
3. The description says what was built, what was tested and how, and what was **not**
   tested.
