# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ESP32-based MySensors WiFi/MQTT gateway with a web UI, telnet interface, OTA updates, and Pushover notifications. Runs on ESP32 DevKit (WROOM) using PlatformIO + Arduino framework.

## Build Commands

```bash
# Default: serial release build
pio run -e esp32_devkitc_serial_release

# Flash via serial
pio run -e esp32_devkitc_serial_release -t upload

# Flash via OTA (IP configured in platformio.ini: 192.168.2.188)
pio run -e esp32_devkitc_ota_release -t upload

# Serial monitor (115200 baud, port /dev/cu.usbserial-0001)
pio device monitor

# Debug build (enables MY_DEBUG, CORE_DEBUG_LEVEL=5)
pio run -e esp32_devkitc_serial_debug -t upload
```

The USB serial port name depends on the cable/hub (`/dev/cu.usbserial-0001`, `-2410`, `-2420` seen); check `ls /dev/cu.usb*` and pass `--upload-port` if it differs from `platformio.ini`.

**Never OTA a change that affects WiFi connecting without testing it on a USB-connected board first** — if the gateway cannot join WiFi, OTA is gone and only USB recovers it.

**Environments:** `esp32_devkitc_serial_release` (default), `esp32_devkitc_serial_debug`, `esp32_devkitc_ota_release`, `esp32_devkitc_ota_debug`. The `esp32_devkitc_serial` and `esp32_devkitc_ota` aliases point to the release variants.

## Required: credentials.h

Create `../../credentials.h` (two directories above the project root, so it can be shared across projects) — **not tracked in git**:

```cpp
#define MY_WIFI_SSID     "your-ssid"
#define MY_WIFI_PASSWORD "your-password"
const char *_token = "...";   // Pushover API token
const char *_user  = "...";   // Pushover user key
```

## Architecture

### Dual-Core Design

The firmware runs two parallel FreeRTOS tasks:
- **Core 1 (MySensors loop):** Handles all RF24 radio communication and MySensors protocol processing. This is the standard Arduino `loop()` managed by the MySensors library.
- **Core 0 (System task — `taskSystemCore`):** Runs WiFi management, NTP sync, web server, OTA, heartbeat, and periodic stats reporting.

A `SemaphoreHandle_t gStatsMutex` protects shared counters (Rx/Tx stats) between cores. A software watchdog in `checkTaskHealthWatchdog()` reboots the device if either core stalls for more than `TASK_HEALTH_WATCHDOG_STALL_MS` (15 s).

### Key Source Files

| File | Role |
|------|------|
| `src/main.cpp` | Entry point; MySensors `receive()` callback; WiFi reconnect logic; NTP; OTA; stats; boot logging |
| `src/WebServer.cpp` | AsyncWebServer setup, SSE event source, all HTTP routes, sensor state cache, node name management |
| `src/config.h` | Feature flags (`OTA`, `WWW`, `TELNET`, `NTP`, `PUSHOVER`), version string, timing constants |
| `src/common.h/.cpp` | Debug print helpers (`dbgprintf`, `dbgprintln`), `formatBytes`, `getCurrentTimeString` |
| `src/diagnostics_ui.h/.cpp` | Builds the telemetry JSON sent to the Debug tab via SSE |
| `src/gw_clients.h/.cpp` | IP-gateway client tracking (used when `WITH_MQTT` is not defined) |
| `src/mysensors_types.h` | String tables for MySensors command/type codes |
| `src/node_diag.h/.cpp` | Node diagnostics (Signal Report / `I_DEBUG`, plus `I_CHILDREN` `C` to clear a repeater's routing table): the web API only queues; `nodeDiagLoop()` in the MySensors loop (core 1) sends one request at a time with retries and matches the answers from `receive()`. Results via `/api/node-diag`. Shared state behind a portMUX; never call time/log functions inside it. |
| `src/uptime.h/.cpp` | `runtime()`, `getBootTime()` helpers |
| `include/platform_compat.h` | ESP32-specific shims: `GATEWAY_FS` (SPIFFS), `gatewayFsBegin()`, WiFi helpers |
| `src/index.h` | Entire web UI HTML + gzipped favicon/icon as `PROGMEM` byte arrays |
| `src/style_css.h` | CSS as a `PROGMEM` string |

### Web UI

The UI is a single-page app served from PROGMEM (no SD card, no LittleFS for HTML). Communication uses **Server-Sent Events** (`/events`) — no polling. The five tabs (Messages, Sensors, Info, Settings, Debug) all update via SSE events with named sections (`"messagesjson"`, `"info"`, `"telemetry"`, etc.).

The sensor state cache (`sensorStates[]`, 256 slots) in `WebServer.cpp` holds the last `C_SET` value per node/sensor pair. This is RAM-only — it resets on reboot.

Each slot carries a `fromTemplate` flag and a `label` field sourced from `nodes.json`. The `type` field follows a pre-seed-only rule: the template populates it once (when the slot is empty); live C_SET messages always overwrite it afterwards. The `label` field is the opposite — it is always authoritative from the template and cleared whenever the template is reloaded or the sensor is absent from the new template. `clearTemplateSensorFlags()` in `WebServer.cpp` encapsulates the reset of both `fromTemplate` and `label` across all used slots; call it together with `clearNodeMeta()` whenever the template state must be fully invalidated.

### Filesystem (SPIFFS)

Persistent data stored in SPIFFS:
- `/boot_count.txt`, `/last_boot_epoch.txt` — survives reboots
- `/bootlog.txt` — bounded ring log (default 200 entries, configurable via Settings UI)
- `/last_restart_marker.txt` — written before intentional reboots to distinguish planned vs. crash
- `/nodes.json` — node name/label template loaded at boot
- `/wifi_repeater_bssid.txt`, `/wifi_authfail_backoff_ms.txt` — persisted WiFi tuning
- `/rf24_pa_level.txt` — nRF24 PA level (0=MIN … 3=MAX), set in the Settings tab
- `/last_state.json` — pre-crash snapshot (heap, RSSI, task stack HWMs, etc.), written **once** on crash boot from RTC memory; absent during normal operation
- `/coredump_info.txt` — IDF core dump summary (crashed task, exception cause, PC, backtrace), written once on crash boot; absent during normal operation

### Crash Monitoring

The firmware captures pre-crash state without any periodic flash writes, using a two-stage mechanism:

**Stage 1 — RTC memory snapshot (zero flash wear):**
`writeLastStateSnapshot()` runs every 5 minutes from `loopSystemCore()` and writes a compact `RtcSnapshot` struct to `RTC_DATA_ATTR static RtcSnapshot gRtcSnapshot` in ESP32 RTC SRAM. RTC SRAM survives all warm resets (panic, watchdog, `esp_restart()`) but is zeroed on power-on/brownout. Cost: ~15 µs DRAM writes, no flash I/O.

**Stage 2 — Crash boot flush:**
`consumeRtcSnapshot()` runs once in `setup()` after `consumeLastRestartMarker()`. It checks the magic sentinel (`0xC0DECAFE`) and the reset reason. If the reset was a crash type (`ESP_RST_PANIC`, `ESP_RST_INT_WDT`, `ESP_RST_TASK_WDT`, `ESP_RST_WDT`) and the magic is valid, it formats the struct to JSON and writes it **once** to `/last_state.json` in SPIFFS. The magic is always cleared afterwards so stale data cannot appear on subsequent normal boots.

**Core dump (IDF flash partition):**
`readAndSaveCoreDump()` runs once in `setup()` after `consumeRtcSnapshot()`. It calls `esp_core_dump_image_check()` / `esp_core_dump_get_summary()` to read the crashed task name, exception cause, PC, fault address, and up to 8 backtrace PC values from the dedicated 64 KB `coredump` flash partition (already present in `min_spiffs.csv`). The summary is saved to `/coredump_info.txt` and the flash partition is erased to avoid stale data on subsequent normal boots. Requires `sdkconfig.defaults` with `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH=y` to be compiled in; guarded by `#ifdef CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH`.

**New HTTP endpoints (WebServer.cpp):**
- `GET /api/last-state` — serves `/last_state.json` (404 if no crash yet)
- `GET /api/coredump` — serves `/coredump_info.txt` (404 if no crash yet)

**Local monitoring script:**
`monitor_gateway.sh` polls `/healthz` via cron every 5 minutes, appends a CSV row to `~/.gw_monitor/gateway_YYYYMM.csv`, and on `boot_count` increment fetches all diagnostic files into `~/.gw_monitor/crash_<timestamp>/`, decodes the backtrace with `xtensa-esp32-elf-addr2line`, and sends a Pushover notification. Fill in `PUSHOVER_TOKEN`/`PUSHOVER_USER` at the top, then add to crontab: `*/5 * * * * /path/to/monitor_gateway.sh`

### MQTT Mode

`WITH_MQTT` is defined in `main.cpp`. MQTT broker is `192.168.2.222:1883`, topics `mygateway1-out` / `mygateway1-in`. To use as a plain IP gateway instead, comment out `#define WITH_MQTT`.

### WiFi Resilience

Two-stage recovery in `loop_Wifi()`:
1. After 5 min offline: hard WiFi stack reset.
2. After 10 min offline: reboot (marker written to SPIFFS first).

Auth-fail backoff and per-AP BSSID locking are runtime-configurable via the Settings tab and persisted to SPIFFS.

The Arduino/IDF driver auto-reconnect is **disabled** (`WiFi.setAutoReconnect(false)` + `WiFi.persistent(false)` in `setupWifiEventLogging()`), so the paced/backed-off `loop_Wifi()`/`beginWifiConnect()` is the sole reconnect path. Rationale: on a WPA2/WPA3-mixed or weak/under-powered AP the ESP32 hits `AUTH_FAIL` (disconnect reason 202); the driver's auto-reconnect then busy-loops the IDF `wifi` task on core 0, starves IDLE0, and trips the IDF **Task WDT** (`esp_reset_reason()==6==ESP_RST_TASK_WDT`).

Static IP is configured behind `WITH_STATIC_IP` in `config.h` (IP/gateway/subnet + **DNS** — DNS is required because `NTP_SERVER[]` are hostnames). `applyStaticIpConfig()` is applied in `before()` (first association) and re-applied in `beginWifiConnect()` (a `WiFi.mode(WIFI_OFF)` recovery clears IP config). Comment out the flag for DHCP.

**AP selection / BSSID lock steering:** the first association is made by the MySensors library, which also re-issues `WiFi.begin(ssid, pass, 0, MY_WIFI_BSSID)` about once a second on core 1 while WiFi is down (a second reconnect path competing with `loop_Wifi()`). So `main.cpp` defines `MY_WIFI_BSSID` as `getWifiConnectBssid()` before `#include <MySensors.h>` (locked BSSID, or NULL when unlocked/fallback active), and the lock is loaded in `before()` because the first begin happens between `before()` and `setup()`. **Never set `WIFI_ALL_CHANNEL_SCAN`**: the full scan takes >1 s, is restarted by every library begin() and never completes — this kept the gateway offline after an OTA. If a BSSID lock is set, `processWifiSteerRequests()` (called from the connected branch of `loop_Wifi()`) checks once after boot — and again after saving a BSSID in Settings — whether `WiFi.BSSID()` matches the lock; if not it calls `WiFi.disconnect()` and the regular paced reconnect path (`beginWifiConnect()`) connects with the lock. `/reconnect` uses the same path (`requestWifiReconnect()`), not `WiFi.reconnect()`. Safety net: if the locked AP is not reached within `CFG_WIFI_BSSID_LOCK_FALLBACK_MS` (45 s) — or after 3× AUTH_FAIL — `gWifiForceAnyApFallback` allows any AP of the SSID until the next successful connect. Limitation: the fallback only triggers while *disconnected* — a lock on an AP that associates but is unusably weak (seen: −91 dBm) stays stuck. Note the ESP32 is 2.4 GHz-only — a 5 GHz BSSID is never reachable. Observed 12/2026: WPA2/WPA3-mixed AP → repeated AUTH_FAIL + Task WDT; WPA2-only repeater fritzi-unten (`7C:FF:4D:FF:E2:4A`) → stable. Keep the gateway locked to a WPA2-only AP.

### mDNS

The gateway advertises itself via mDNS on startup and after every WiFi reconnect. It is reachable at `GatewayESP32.local` (`MY_HOSTNAME`) on the LAN. HTTP (port 80) and Telnet (port 23) services are registered. Implemented in `startMdns()` in `main.cpp`; called from `setup()` and from the got-IP event handler in `loop_Wifi()`.

### Sending Commands to Nodes

`sendBinaryActuatorCommand()` sends `C_SET / V_STATUS` to actuators. `sendInternalNodeCommand()` sends raw `C_INTERNAL` messages (reboot, discover, etc.) — triggered from the Sensors tab context menu.

## Feature Flags (src/config.h)

All features are compile-time flags: `OTA`, `WWW` (web UI on port 80), `TELNET` (port 23), `NTP`, `PUSHOVER`, `WITH_STATIC_IP` (fixed station IP + DNS; comment out for DHCP), `WIFI_DISABLE_POWERSAVE`. `WITH_MQTT` is defined in `main.cpp` rather than `config.h`.

### nRF24 PA Level

`MY_RF24_PA_LEVEL` is mapped to the variable `gRf24PaLevel` (defined before `#include <MySensors.h>` in `main.cpp`). MySensors computes `RF24_RF_SETUP` from it for the radio init **and** for the transport sanity check every 15 min (RF_SETUP register must equal `RF24_RF_SETUP`, else the transport is re-initialised) — so a runtime change must go through the variable, never only through the register. The level is loaded from SPIFFS in `before()` (ahead of the radio init); the web task only stores a request, `applyPendingRf24PaLevel()` writes the register on core 1 (radio/SPI owner). Default HIGH: until 12/2026 the code had `#define RF24_PA_LEVEL RF24_PA_MAX` (wrong macro name, no effect), so the gateway always ran with the library default PA_HIGH while the repeater nodes use MAX.

## Hardware Pin Mapping

- **RF24 CE:** GPIO17, **CSN:** GPIO5, SPI on default HSPI (SCK=18, MISO=19, MOSI=23)
- **LEDs:** ERR=GPIO32 (red), RX=GPIO33 (green), TX=GPIO27 (yellow)
