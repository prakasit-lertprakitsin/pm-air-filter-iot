# Hardware — Wiring, Checklist, BOM

Retrofit of the DIY air purifier in `docs/science-project-air-purifier.pdf`.
Firmware spec: `docs/flows/202605271542-pm25-auto-fan-flow.html`.
Sketch: `firmware/pm_auto_fan/`.

⚠ **Mains AC 220 V is involved.** Anything on the load side of the relay
(fan, ozone tube, AC line/neutral/earth) MUST be wired with the supply
unplugged. If you are not comfortable with mains wiring, get someone who is.

---

## 1. Bill of Materials (BOM)

### 1.1 Existing (already in the purifier — keep)

| # | Item | Spec | Qty | Notes |
|---|---|---|---:|---|
| E1 | พัดลมดูดอากาศ (exhaust fan) | AC 220 V / 50 Hz, ≤ 250 V, 1 phase | 1 | Switched by the new relay |
| E2 | ไส้กรอง Xiaomi 3-layer | HEPA Class13 + activated carbon, 0.3 µm @ 99.97 % | 1 | No change |
| E3 | หลอดโอโซน (ozone tube) | AC 220 V / 50 Hz, 6 W, 100–150 mg/h | 1 | **Untouched** — stays on its own manual switch |
| E4 | สวิตช์ manual (filter, ozone) | rocker, 250 VAC | 2 | Filter switch may stay in series with the relay as override |
| E5 | กล่อง PVC | 200 × 300 × 100 mm | 1 | Houses the new MCU box too |

### 1.2 New parts to source

| # | Item | Spec / model | Qty | Approx. ฿ | Where to buy (TH) |
|---|---|---|---:|---:|---|
| N1 | ESP8266 board | NodeMCU v2 Amica **or** Wemos D1 Mini (CP2102 USB-UART) | 1 | 120–180 | Cytron, Arduitronics, Lazada/Shopee "NodeMCU CP2102" |
| N2 | PM2.5 sensor | Plantower **PMS7003 / G7** + breakout/cable (UART, 3.3 V logic, 5 V power) | 1 | 700–900 | "PMS7003 G7" on Shopee/Lazada/Inex |
| N3 | Relay module | 1-ch opto-isolated, **5 V coil, ≥ 5 A / 250 VAC**, with JD-VCC jumper | 1 | 40–80 | "1-channel relay 5V opto" any electronics shop |
| N4 | Step-down / power | 5 V 1 A supply for the MCU + relay (USB charger or HLK-PM01 if integrated) | 1 | 50–250 | — |
| N5 | Dupont jumper cables | F-F, 20 cm | 10+ | 30 | — |
| N6 | Heat-shrink + mains-rated wire | 18 AWG / 1 mm² for AC, 22 AWG for DC | a few m | 50 | — |
| N7 | Spade terminals for fan AC line | 6.3 mm female | 4 | 20 | — |
| N8 | Fuse holder + glass fuse | 250 VAC / 1 A inline on the fan live | 1 | 40 | Recommended even though the original wasn't fused |

Approximate new-parts total: **~ 1,100–1,500 ฿** (excluding shipping).

---

## 2. Wiring diagram — ASCII

```
                                       ┌──────────────────────────────┐
                                       │  AC 220 V mains  (LIVE/NEUT) │
                                       └──────────────┬───────────────┘
                                                      │ LIVE
                                              [Fuse 1 A] (N8, recommended)
                                                      │
              ┌─────────── original manual filter SW ─┤  (optional override; keep or remove)
              │                                       │
              │                                       │
   ┌──────────┴──────────┐                            │
   │   Relay module      │     COM o─────────────────┘
   │   (1-ch opto, 5 V)  │     NO  o─── Fan LIVE (E1)
   │                     │     NC  o─── (n/c)
   │   VCC ── 5 V        │
   │   GND ── GND ───────┼───────────────────── GND bus
   │   IN  ── D1 GPIO5 ──┼──┐
   │   JD-VCC jumper ON  │  │                  (active-LOW expected)
   └─────────────────────┘  │
                            │
   ┌─────────────────────┐  │
   │  ESP8266 NodeMCU /  │  │
   │  Wemos D1 Mini      │  │
   │                     │  │
   │   D1  ──────────────┴──┘
   │   D5 ◀──── PMS7003 TX
   │   D6 ─────▶ PMS7003 RX   (optional, sleep/wake only)
   │   3V3                                   (do NOT power PMS from 3.3 V)
   │   5V (Vin) ── 5 V rail
   │   GND ───── GND bus
   │   USB ── CP2102 (programming/log)
   └─────────────────────┘

   ┌─────────────────────┐
   │  PMS7003 / G7       │
   │   VCC ── 5 V        │     (sensor regulates its own 3.3 V internally)
   │   GND ── GND bus    │
   │   TX  ──▶ D5 (GPIO14)
   │   RX  ◀── D6 (GPIO12) (optional)
   │   RESET, SET ── pulled HIGH on board (leave)
   └─────────────────────┘

   ┌─────────────────────┐
   │  Ozone tube         │  Stays on its OWN manual switch (E3 + one of E4).
   │  (AC 220 V, 6 W)    │  Not connected to the MCU. Not connected to the relay.
   └─────────────────────┘
```

Notes:

- **GND bus** = a single common ground node tying MCU GND, PMS7003 GND, and relay coil GND.
- **5 V rail** = MCU `Vin` / `5V`, PMS7003 VCC, relay VCC. Use one supply ≥ 1 A; the PMS7003 fan draws bursts.
- The relay's **JD-VCC jumper** isolates the coil supply from the logic supply when removed. For a single shared 5 V supply, leave the jumper **ON**.

---

## 3. Wiring diagram — Mermaid (renders in the flow doc)

```mermaid
flowchart LR
  AC[AC 220V mains] --> FUSE[Fuse 1A]
  FUSE --> SW[Manual filter switch optional]
  SW --> RC[Relay COM]
  RC -. NO contact .-> FAN[Exhaust fan AC 220V]

  PSU[5V 1A supply] --> VBUS[5V rail]
  VBUS --> MCU_5V[ESP8266 Vin/5V]
  VBUS --> PMS_VCC[PMS7003 VCC]
  VBUS --> RLY_VCC[Relay VCC]

  GND[GND bus] --- MCU_GND[ESP8266 GND]
  GND --- PMS_GND[PMS7003 GND]
  GND --- RLY_GND[Relay GND]

  PMS_TX[PMS7003 TX] --> D5[ESP D5 GPIO14 SS RX]
  D6[ESP D6 GPIO12 SS TX] --> PMS_RX[PMS7003 RX optional]
  D1[ESP D1 GPIO5] --> RLY_IN[Relay IN active-LOW]

  OZ[Ozone tube AC 220V] --- MAN[Independent manual switch]
  MAN --- AC
```

---

## 4. Wire-up safety checklist

Run through this **before plugging anything in**. Tick each box.

### 4.1 Before any power is applied

- [ ] All AC mains wires are unplugged from the wall.
- [ ] Original purifier opened, existing wiring photographed for reference.
- [ ] BOM items above are all on the bench.
- [ ] PMS7003 cable polarity confirmed against the breakout pinout (TX/RX labels can flip between sellers).
- [ ] Relay module identified as **opto-isolated** (look for the optocoupler IC + JD-VCC jumper). If not, replace it.
- [ ] Relay rating ≥ 5 A / 250 VAC, **not** the 10 A / 30 VDC marking only.
- [ ] Mains-rated wire (≥ 18 AWG / 1 mm²) used for fan live + neutral. Dupont jumpers are for the DC side only.

### 4.2 DC side (low-voltage)

- [ ] Single common GND tying ESP GND ↔ PMS GND ↔ relay GND.
- [ ] PMS7003 VCC on 5 V (not 3.3 V — the sensor's internal regulator needs the headroom).
- [ ] PMS7003 TX → ESP **D5 (GPIO14)**, not the other way around.
- [ ] PMS7003 RX → ESP **D6 (GPIO12)** if you want sleep/wake; otherwise leave floating.
- [ ] Relay IN → ESP **D1 (GPIO5)**.
- [ ] No load wired to GPIO0/D3, GPIO2/D4, GPIO15/D8 (boot-strap pins).
- [ ] Relay JD-VCC jumper is ON if you share one 5 V supply (default for this build).

### 4.3 AC side (mains)

- [ ] Mains LIVE goes through the **relay COM ↔ NO** path to the fan LIVE. Never wire LIVE direct to the fan unless the relay is bypassed by design.
- [ ] Mains NEUTRAL goes straight to the fan NEUTRAL.
- [ ] Earth (if the fan has one) goes to the existing earth bus — not through the relay.
- [ ] Inline fuse (1 A glass) on the fan LIVE, on the supply side of the relay.
- [ ] Ozone tube wiring is **physically separate** from the relay output — the ozone manual switch is on its own LIVE branch.
- [ ] Every mains splice is crimped + heat-shrunk, no exposed copper.
- [ ] The MCU/relay PCB cannot move and short to the AC terminals (foam, hot glue, or a sub-enclosure).

### 4.4 First power-on (DC only, AC unplugged)

- [ ] Power the 5 V rail from USB. ESP8266 LED comes up; relay LED stays OFF (fail-safe).
- [ ] Flash `firmware/pm_auto_fan/pm_auto_fan.ino` via Arduino IDE.
- [ ] Serial monitor @ 74880 baud shows `[pm_auto_fan] boot` → `warm-up complete` after 30 s.
- [ ] Breathe near the sensor: PM2.5 reading rises. After ~10 averaged frames above 35 µg/m³, relay LED clicks ON.
- [ ] Walk away for 1–2 min: reading falls back, relay clicks OFF below 20 µg/m³.
- [ ] No relay chatter when reading hovers in the 20–35 band.

### 4.5 AC power-on

- [ ] AC mains plug only inserted **after** the MCU box is closed and the case is screwed shut.
- [ ] Fan responds to relay clicks (audible + visible airflow).
- [ ] Ozone manual switch still toggles the ozone tube independently.
- [ ] Leave running 15 minutes; no warm spots on the relay coil or PCB.

---

## 5. Open items

- Relay polarity (`RELAY_ACTIVE_LOW`) — confirm against the actual module. Some active-HIGH modules exist; the firmware constant is one line to flip.
- Whether to keep the original filter manual switch in series with the relay output (override) or remove it. Current diagram keeps it as `optional`.
- Whether to add a current-sense or simple LED indicator to the fan side so the user can tell at a glance that the fan is running.
