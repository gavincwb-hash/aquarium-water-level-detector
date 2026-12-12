<div align="center">

# Aquarium 8-Level Water Level Detector

### <span style="color:#e53935;font-size:1.4em">⚠️ This entire project was created by an AI Agent ⚠️</span>

> Firmware, web console, wiring diagrams and all documentation were generated and maintained by an AI Agent.

</div>

> [中文](README.md)

An aquarium water level monitor built on **ESP32-S3 SuperMini + HW-103 (LM393) comparator module + HW-080 fork probe**.
It turns a plain wet/dry switch into a **0–8 level gauge**, with a Vue web console embedded in the firmware,
WiFi provisioning, mDNS, OTA updates, three detection modes and user-friendly self-calibration.

---

## Features

- **8 water levels** (0 = dry, 1–8 = the eight marks on the probe)
- **Three detection modes**, auto-detected or manually selected
  - `DO`: reads the LM393 digital pin via the MCU ADC in millivolts — lowest noise, recommended for daily use
  - `AO`: reads the module's analog pin, continuous voltage
  - `AODO`: both channels judged independently with cross-check, catches loose wiring / probe faults
- **Median curve template**: per-level median of four real hardware curves; swapping in another board of the same model stays within ±1 level
- **Three-step self-calibration**: dry / first contact / full, remaining levels auto-filled — no Agent required
- **Automatic endpoint tracking**: hold water at min and max for 10 s each to recalculate the range
- **Over-range warning**: explicit notice when voltage exceeds the current table's level-8 point, so "half full reads 8" is no longer silently accepted
- **Web console**: Vue 3 minified and embedded in firmware (no CDN); live chart, calibration table, mode switch, OTA
- **WiFi provisioning**: falls back to `WaterLevel-Setup` AP; enter SSID/password in a browser
- **mDNS**: `http://waterlevel.local`
- **OTA**: ArduinoOTA plus browser `POST /update`
- **RGB status LED**: on-board WS2812 on GPIO48 — green = water, red = dry
- **Intermittent power**: when VCC is wired to a GPIO, power the probe only every N seconds to reduce electrolysis
- **Serial CLI**: `scan` / `wifi` / `status` / `watch` / `probe` / `lv` / `lvmark` and more

---

## Hardware

| Part | Notes |
|---|---|
| ESP32-S3 SuperMini | 4 MB flash, no PSRAM, native USB-CDC |
| HW-103 | LM393 comparator module with DO / AO outputs and a trim pot |
| HW-080 | Nickel-plated fork probe with 8 horizontal marks |
| Jumper wires | 3 (DO / GND / VCC), optional 4th for AO |

### Wiring

| Module pin | ESP32-S3 |
|---|---|
| DO | GPIO4 (required) |
| AO | GPIO5 (optional; enables AO / AODO modes) |
| GND | GND |
| VCC | 3V3 (always on), or any GPIO 6–13 for intermittent power (auto-detected) |

On-board LED is on GPIO48. The illustrated wiring guide is [`接线教程.html`](接线教程.html) (Chinese).

---

## Quick start

### 1. Build and flash

Requires [PlatformIO Core](https://platformio.org/):

```bash
pio run -e esp32-s3-supermini -t upload
```

First flash over USB (default `COM22` in `platformio.ini` — change to your port).

### 2. WiFi provisioning

On first boot with no saved WiFi, the device opens an AP:

1. Connect to `WaterLevel-Setup` (password `waterlevel`)
2. Open `http://192.168.4.1`
3. Enter your WiFi SSID and password, save, reboot

Or over serial:

```
wifi <ssid> <pass>
```

### 3. Open the console

```
http://waterlevel.local
```

Or run `status` on the serial console to see the device IP.

### 4. Calibrate (important)

Calibrate once on any new board, otherwise "half full shows level 8" can happen:

1. **Fully out of water** — take the probe completely out, wait for a stable reading → click `1. Dry`
2. **Just touching water (level 1)** — water barely touches the probe tip → click `2. Level 1`
3. **Full (level 8)** — water reaches the top mark → click `3. Level 8`

The table becomes valid after steps 1 and 3; step 2 is strongly recommended because it anchors the low end
(level-1 position varies by 3.7× across four boards). Levels 2–7 are auto-filled from the template;
the table's "Source" column marks each row as measured or interpolated.

For an even easier path: hold water at min and max for 10 seconds each and the auto-endpoint tracker will rescale by itself.

---

## Modes

| Mode | Wiring | Use case |
|---|---|---|
| DO | DO only | Daily use, best noise performance |
| AO | AO only | Raw continuous voltage |
| AODO | DO + AO | Catch asymmetric faults, very turbulent tanks, hardware comparison |

Measured findings: **AODO fusion is not more accurate than a single channel**; AO noise is about 3.6× DO;
0 real cross-check alarms in 2200 samples (but it does catch a floating pin during unplugging). DO + calibration is enough.

---

## Project layout

```
.
├── src/main.cpp              # Firmware: WebServer / level judging / calibration / OTA / CLI
├── include/
│   ├── config.h              # Early config header (kept for reference)
│   └── web_ui.h              # Embedded Vue console and INDEX_HTML
├── data/
│   ├── vue.js                # Vue 3 production build
│   └── vue.js.gz             # Compressed build embedded in firmware
├── partitions_ota.csv        # Dual OTA partition table
├── platformio.ini            # PlatformIO config
├── tools/
│   ├── monitor.py            # 4 Hz CSV logger (mode + calibration snapshots)
│   ├── analyze.py            # Three-mode comparison / cross-board error analysis
│   └── 开始记录.bat          # Windows double-click logger launcher
├── assets/                   # Wiring diagrams, part photos, generator scripts
├── firmware_v3.3.0.bin       # Current firmware (only latest release published)
├── 接线教程.html             # 16-section wiring and debugging tutorial (Chinese)
├── 水位等级标定.md           # 14-section calibration theory and four-board analysis (Chinese)
├── 两种供电方案.md           # Always-on vs switched power (Chinese)
└── README.md / README_EN.md  # Chinese / English docs
```

---

## Tools

```bash
# Record 15 minutes at 4 Hz
python tools/monitor.py data.csv 900 0.25 "DO-board5"

# Analyze plateaus, three-way errors, noise
python tools/analyze.py data.csv

# Cross-hardware no-calibration comparison (needs .meta.json)
python tools/analyze.py set1.csv set2.csv --expect 0
```

`monitor.py` writes a calibration snapshot to `<csv>.meta.json` whenever the table changes; `analyze.py` uses it for cross-board error analysis.

---

## Findings

See [`水位等级标定.md`](水位等级标定.md) (Chinese). Highlights:

- Four boards of the same model: DO span 154–210 mV; the difference is mostly **curve shape**, not scale
- With the median shape template, two-point calibration error is within **±1 level** on all boards
- Without calibration, error reaches +2 ~ +4 levels; with calibration, ±1
- AO noise is 3.6× DO; AODO fusion adds no accuracy, only cross-checking
- HW-103 DO is an LM393 comparator output — **absolute voltage differs per module**, so endpoints must be calibrated per board

---

## Notes

- Default OTA / AP password is hardcoded as `waterlevel`, fine for a local bench. Change `AP_PASS` / `OTA_PASS` in `src/main.cpp` before any public deployment.
- Continuous probe power causes electrolytic corrosion; use switched power (VCC to a GPIO) with a duty cycle if long-term installation is planned.
- WiFi credentials are stored in ESP32 NVS, not in source.

---

## License

Personal project, free to use. See the hardware vendors for image/module rights.
