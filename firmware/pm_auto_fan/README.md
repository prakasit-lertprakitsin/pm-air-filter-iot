# `pm_auto_fan` — PM2.5 Auto-Fan Controller

ESP8266 firmware that reads PM2.5 from a Plantower PMS7003 / G7 over
SoftwareSerial and switches an AC mains fan through an opto-isolated relay.

See `docs/flows/202605271542-pm25-auto-fan-flow.html` for the full behavior
spec (sequence diagram, state machine, pin map, edge cases).

## Wiring

| Signal              | ESP8266 pin | GPIO   | Notes                              |
| ------------------- | ----------- | ------ | ---------------------------------- |
| PMS7003 TX → MCU    | D5          | GPIO14 | SoftwareSerial RX, 9600 8N1        |
| PMS7003 RX ← MCU    | D6          | GPIO12 | optional (sleep/wake)              |
| Relay IN            | D1          | GPIO5  | active-LOW assumed (see `config.h`)|
| PMS7003 VCC         | 5V          | —      | sensor regulates internally        |
| Relay VCC           | 5V (Vin)    | —      | most blue modules need 5V coil     |
| Common GND          | GND         | —      | tie MCU / sensor / relay GND       |

The fan and ozone tube in the original purifier are AC 220 V / 50 Hz. The
relay MUST be opto-isolated and mains-rated (≥ 5 A / 250 VAC). Keep all
mains wiring on the load side of the relay only — never near the MCU.

The ozone tube stays on its existing manual switch. This firmware does not
sense or drive it.

## Toolchain

- Arduino IDE with the **ESP8266** board package (`esp8266` by ESP8266 Community).
- Board: "NodeMCU 1.0 (ESP-12E Module)" or "LOLIN(WEMOS) D1 R2 & mini".
- Port: CP2102 (typically `/dev/ttyUSB0` on Linux / WSL with `usbipd`).
- Libraries (install via Library Manager):
  - **PMS** by Mariusz Kacki (fu-hsi) — Plantower frame parser.
  - SoftwareSerial — bundled with the ESP8266 core, no install needed.

## Build / upload

GUI-driven from Arduino IDE: open `pm_auto_fan.ino`, select board + port,
click **Upload**. There is no `arduino-cli` workflow yet.

## Configuration

All tunables live in `config.h`:

- `PM25_TURN_ON` / `PM25_TURN_OFF` — hysteresis band (default 35 / 20 µg/m³).
- `SAMPLE_BUFFER` — rolling-mean window in frames (default 10).
- `WARMUP_MS` — sensor warm-up before trusting readings (default 30 s).
- `FAULT_TIMEOUT_MS` — silence threshold that drops the loop to Fault.
- `RELAY_ACTIVE_LOW` — flip if your relay module is active-HIGH.

## Safety notes

- On boot, on Fault, and on sensor failure the relay is driven OFF. The
  original purifier's manual default is also OFF, so the user is never
  surprised by an unexpected fan start.
- The ozone tube is intentionally out of scope. Do not extend this firmware
  to drive or sense it without a separate safety review — O₃ ≥ 0.25 ppm
  damages lung tissue.
