# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Context

A retrofit upgrade for an existing DIY air purifier (a science-project build documented in `docs/science-project-air-purifier.pdf`). The original device combines an ozone generator and a fan; this project adds **only** a PM2.5 sensing + automatic fan control loop. The ozone generator is intentionally out of scope and must not be wired into or commanded by this firmware.

Current stage: hardware/firmware not yet written. The repo currently contains the reference PDF and orchestration state only.

## Hardware

- **MCU**: ESP8266 board with CP2102 USB-UART bridge (NodeMCU v2 / Wemos D1 Mini class).
- **PM sensor**: Plantower PMS7003 (also marketed as "G7"). 3.3V logic, UART, supports active/passive modes and sleep.
- **Actuator**: Relay module driving the existing fan circuit. Ozone generator circuit is left untouched.
- **Power**: Reuse the original purifier's supply where possible; relay must isolate fan mains from the MCU side.

### Proposed pin map (confirm before flashing)

ESP8266 has only one hardware UART available for the user (the second is TX-only and shared with logging). PMS7003 must therefore live on `SoftwareSerial`.

- PMS7003 TX → ESP8266 D5 (GPIO14) — SoftwareSerial RX
- PMS7003 RX → ESP8266 D6 (GPIO12) — SoftwareSerial TX
- Relay IN  → ESP8266 D1 (GPIO5) — avoid boot-strap pins (D3/D4/D8) for the relay line
- PMS7003 VCC → 5V (sensor regulates internally), GND common with MCU

Boot-strap pins to avoid for outputs that drive external loads at boot: GPIO0 (D3), GPIO2 (D4), GPIO15 (D8). GPIO16 (D0) has no interrupt and no internal pull-up — fine as a plain output but not for the sensor.

## Firmware

- **Toolchain**: Arduino IDE with the ESP8266 board package (`esp8266` by ESP8266 Community). No PlatformIO project files yet.
- **Board selection in Arduino IDE**: "NodeMCU 1.0 (ESP-12E Module)" or "LOLIN(WEMOS) D1 R2 & mini", depending on the actual board.
- **Upload**: Standard USB via CP2102. On Linux/WSL the device usually appears as `/dev/ttyUSB0`; the user must have permission (e.g. `dialout` group) or the port forwarded into WSL via `usbipd`.
- **Libraries**: `SoftwareSerial` (bundled with the ESP8266 core). A Plantower PMS parser library (e.g. `PMS Library` by Mariusz Kacki / `fu-hsi`) is preferred over hand-rolling the 32-byte frame parser. Pin the version in code comments once chosen.

### Control loop expectations

The firmware is a simple sense → decide → actuate loop. When implementing or changing it:

- Use **hysteresis**, not a single threshold, when switching the fan, to prevent relay chatter near the setpoint. A reasonable default is `ON` at PM2.5 ≥ 35 µg/m³ and `OFF` below 20 µg/m³ (aligned with WHO/Thai AQI "moderate" boundaries), but treat these as configurable constants at the top of the sketch.
- **Average** several PMS7003 frames (the sensor emits ~1 Hz) before deciding, to filter spikes from door openings etc.
- Respect the PMS7003 **warm-up window** (≥ 30 s after power-on / wake) before trusting readings.
- The relay must **fail safe**: on sensor read failure or startup, leave the fan in whichever state matches the existing purifier's manual default (currently: off). Never command the ozone generator.

## Repository Layout

```
docs/
  science-project-air-purifier.pdf   # original build / context. Read for the existing wiring and enclosure.
.omc/                                # oh-my-claudecode orchestration state. Not part of the build.
```

Firmware lives at `firmware/pm_auto_fan/` (Arduino IDE sketch layout):

```
firmware/pm_auto_fan/
  pm_auto_fan.ino    # main loop + state machine
  config.h           # pin map, thresholds, polarity flags
  README.md          # wiring table + build/upload steps
```

## Common Commands

No build/test scripts exist yet. Arduino IDE is GUI-driven; once a sketch exists, compile and upload from the IDE. If the project later moves to `arduino-cli` or PlatformIO, document the exact commands here.

To read the PDF reference, `poppler-utils` (`pdftotext`, `pdfinfo`) is not installed in this environment — install it before attempting `Read` on the PDF, or use a Python PDF library.

## Out of Scope (do not implement without explicit confirmation)

- Driving, sequencing, or sensing the **ozone generator**.
- Display output (OLED/LCD) — explicitly deferred.
- Cloud/MQTT/Blynk integration — possibly added later, not now.
- OTA updates — not yet decided.

## Existing system (from `docs/science-project-air-purifier.pdf`)

The PDF documents the original DIY purifier. Key facts that affect this firmware:

- **Fan**: AC mains 220V / 50Hz, single phase, ≤250V — a standard Thai household exhaust fan (พัดลมดูดอากาศ). The relay MUST be opto-isolated, mains-rated (≥5 A / 250 VAC), and the mains wiring kept on the load side of the relay only.
- **Ozone tube**: AC 220V 50Hz, 6 W, ~100–150 mg/h. Has its OWN manual switch and is independent of the fan loop. Treat as black-box — never wire it through the ESP8266.
- **Filter stack**: Xiaomi 3-layer cartridge — coarse / HEPA Class13 / activated carbon. PM2.5 capture is on layer 2.
- **Manual control today**: two independent toggle switches (filter, ozone). The retrofit replaces the filter switch with a relay driven by the ESP8266; the ozone switch stays manual.
- **Safety note from the source**: O₃ ≥ 0.25 ppm damages lung tissue. The PDF recommends 15–30 min on, then 1–2 h rest. Even though firmware doesn't touch ozone, do NOT add features that could cause the ozone tube and the room occupants to coexist longer than designed (e.g. don't tie fan-on logic to "ozone is running"; keep them decoupled).

A UTF-8 text dump lives at `docs/science-project-air-purifier.txt` (generated with `pdftotext -layout`). Regenerate if the PDF changes.

## Open Decisions

These are unresolved; ask before assuming a value:

- Exact ESP8266 board variant (NodeMCU v2 Amica vs Wemos D1 Mini — both use CP2102, both fit the pin map).
- Relay module active-HIGH vs active-LOW (affects `digitalWrite` polarity and the safe boot state — most cheap blue modules are active-LOW).
- Final PM2.5 thresholds and averaging window.
- Whether to keep the original filter switch in series with the relay (manual override) or remove it.
