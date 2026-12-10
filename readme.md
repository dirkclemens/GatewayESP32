# GatewayESP32

MySensors WiFi Gateway auf Basis eines **ESP32 DevKit (ESP32-WROOM)** mit moderner Web-UI, Telnet-Interface und Pushover-Benachrichtigungen.

Version: **2.4.1**

## Features

- 📡 **MySensors WiFi-Gateway** — empfängt nRF24L01+-Funknachrichten und leitet sie ins Netzwerk weiter
- 🌐 **Moderne Single-Page Web-UI** (5 Tabs, Server-Sent Events, kein Polling)
- 📟 **Telnet-Interface** für Live-Debugging
- 🔔 **Pushover-Benachrichtigungen** (optional)
- 🕐 **NTP-Zeitsynchronisation**
- ⚡ **OTA-Updates** über PlatformIO oder `espota.py`
- 💾 HTML/CSS/JS vollständig in PROGMEM (Flash) — kein RAM-Verbrauch für die UI

## Web-UI

Die Web-Oberfläche ist über `http://<gateway-ip>/` erreichbar und enthält fünf Tabs:

| Tab | Inhalt |
|-----|--------|
| **📨 Messages** | Live-Tabelle der letzten 30 MySensors-Nachrichten (Zeit, Node, Sensor, Cmd, Typ, Payload) |
| **📊 Sensors** | Pro-Node-Karten mit dem letzten empfangenen Wert (`C_SET`) je Sensor inkl. Zeitstempel, `V_STATUS`-Switches und Node-Context-Menü für Internal-Kommandos |
| **ℹ️ Info** | Gateway-Statistiken (Heap, RSSI, Rx/Tx-Zähler) + Aktionen: Reboot, Reconnect, Bootlog, Log löschen |
| **⚙️ Settings** | Laufzeit-Einstellungen (Intervall, Debug, Live-Updates, Telnet, OTA-Fenster, WLAN-TX-Power, nRF24-PA-Level) und Node-Namen-Verwaltung (`nodes.json`) |
| **🔧 Debug** | Telemetrie-Badges, Heap/Frag-Chart, Log-Level-Filter, Debug- und Indicator-Log, LED-Status |

### Screenshots

Zum Vergrößern auf ein Bild klicken.

<table>
  <tr>
    <td align="center" valign="top" width="33%">
      <a href="screenshots/messages.png"><img src="screenshots/messages.png" width="280" alt="📨 Messages"></a><br>
      <sub>📨 Messages</sub>
    </td>
    <td align="center" valign="top" width="33%">
      <a href="screenshots/sensors.png"><img src="screenshots/sensors.png" width="280" alt="📊 Sensors"></a><br>
      <sub>📊 Sensors</sub>
    </td>
    <td align="center" valign="top" width="33%">
      <a href="screenshots/info.png"><img src="screenshots/info.png" width="280" alt="ℹ️ Info"></a><br>
      <sub>ℹ️ Info</sub>
    </td>
  </tr>
  <tr>
    <td align="center" valign="top" width="33%">
      <a href="screenshots/settings.png"><img src="screenshots/settings.png" width="280" alt="⚙️ Settings"></a><br>
      <sub>⚙️ Settings</sub>
    </td>
    <td align="center" valign="top" width="33%">
      <a href="screenshots/debug.png"><img src="screenshots/debug.png" width="280" alt="🔧 Debug"></a><br>
      <sub>🔧 Debug</sub>
    </td>
    <td></td>
  </tr>
</table>

### Sensor-Tab

Alle eingehenden `C_SET`-Nachrichten werden im Browser-Speicher der aktuellen Session gehalten. Beim Wechsel zwischen Tabs bleiben die Daten erhalten. Es werden keine Messwerte auf dem Gateway gespeichert.

Zusätzlich:

- Für Sensoren mit Typ `V_STATUS` (und `V_LIGHT`) wird ein UI-Switch angezeigt.
- Sensoren mit `V_LIGHT_LEVEL` (z. B. `S_LIGHT_LEVEL`) bekommen **keinen** Switch.
- Jede Node-Karte hat ein Context-Menü mit MySensors Internal-Kommandos:
  - Reboot (`type=13`)
  - Presentation (`type=19`)
  - Discover (`type=20`)
  - Heartbeat (`type=18`)
  - Diagnose-Abfragen (Signal Report `type=29`, `I_DEBUG` `type=28`), siehe [Node-Diagnose](#node-diagnose)
- Es gibt eine zusätzliche Karte `#255 Gateway / Broadcast`, über die Internal-Kommandos an alle Nodes gesendet werden können.

Nachrichtenformat der Internal-Kommandos:

```text
<nodeId>;255;3;0;<type>;
```

Beispiele:

- Reboot an Node 23: `23;255;3;0;13;`
- Discover Broadcast: `255;255;3;0;20;`

Technischer Hinweis: Das Menü wird dynamisch im Viewport positioniert (Flip nach oben/seitlich und Best-Fit-Clamping bei kleinen Displays).

### Node-Diagnose

Wie früher in FHEM per `get` lassen sich Funk- und Prozessordaten eines Nodes abfragen. Der
Node muss dafür mit `MY_SIGNAL_REPORT_ENABLED` (Signal Report) bzw. `MY_SPECIAL_DEBUG`
(`I_DEBUG`) gebaut sein.

Menü **Diagnose** in jeder Node-Karte:

| Menüpunkt | fragt ab |
|---|---|
| Alle Werte abfragen | Funk- und Prozessorwerte (`R!`, `U`, `T`, `P`, `V`, `M`, `F`) |
| Funkwerte (Signal Report) | `R!`, `U`, `T`, `P` (braucht `MY_SIGNAL_REPORT_ENABLED`) |
| Prozessorwerte (Debug) | `V`, `M`, `F` (braucht `MY_SPECIAL_DEBUG`) |
| Routing-Tabelle | `R` (braucht `MY_SPECIAL_DEBUG`, nur Repeater) |
| Routing-Tabelle leeren … | `I_CHILDREN` `C`, nur Repeater, mit Rückfrage (siehe unten) |

Die Ergebnisse erscheinen ohne Popup unten in der Node-Karte, mit Uhrzeit; solange noch
abgefragt wird, steht dort „wird abgefragt“. Ein Tooltip auf jeder Zeile erklärt den Wert.
Der Bereich **Diagnose** ist einklappbar (Klick auf die Kopfzeile) und standardmäßig
eingeklappt; eingeklappt zeigt er nur die Uhrzeit der letzten Antwort. Eine neue Abfrage
klappt ihn auf. Der Zustand je Node bleibt im Browser gespeichert (`localStorage`).

| Zeile in der Karte | Anfrage | Bedeutung |
|---|---|---|
| Funkstrecke | `29` `R!` | Der Node schickt eine Testnachricht an seinen Parent und meldet deren Ersatz-RSSI. Das nRF24 misst kein RSSI; MySensors rechnet die Wiederholungen um (−29 dBm = 0, −104 dBm = 15). Anzeige z. B. `-45 dBm (2 Wdh.)`. |
| Verbindungsqualität | `29` `U` | Mittelwert der Verbindung zum Parent (dBm, gleiche Skala) |
| Sendeleistung | `29` `T` + `P` | eingestellte Sendeleistung, z. B. `0 dBm · 100 %` (PA MAX) |
| Prozessorspannung | `28` `V` | Versorgungsspannung am Prozessor (mV, angezeigt in V) |
| Freier Speicher | `28` `M` | freier RAM in Byte |
| Taktfrequenz | `28` `F` | 1/10 MHz, angezeigt in MHz |
| Leitet weiter an | `28` `R` | Routing-Tabelle, nur Repeater, eigener Menüpunkt (siehe unten) |

**Leitet weiter an (Routing-Tabelle):** Ein Repeater merkt sich, über welchen Nachbarn er
jeden Node hinter sich erreicht. `3 direkt` heißt: Node 3 hängt unmittelbar an diesem
Repeater. `103 über 24` heißt: Nachrichten an Node 103 gibt dieser Repeater an Repeater 24
weiter. Nodes, die nicht über diesen Repeater laufen, erscheinen nicht. Der Repeater sendet
je Eintrag eine Nachricht im Abstand von 200 ms; die Abfrage ist fertig, wenn 1,5 s lang
nichts mehr kommt.

**Routing-Tabelle leeren:** Ein Repeater lernt seine Wege aus dem Funkverkehr und speichert sie
im EEPROM. Von selbst löscht MySensors dort nie etwas. Ein Repeater, der seit Jahren läuft,
zeigt deshalb auch Nodes, die es nicht mehr gibt, oder alte Umwege (z. B. über einen
abgeschalteten Repeater). Das stört kaum: Der Repeater nutzt einen Eintrag nur, wenn er eine
Nachricht an diesen Node weiterleiten soll, und ein Eintrag wird korrigiert, sobald der Node
wieder über ihn sendet.

Zum Aufräumen gibt es im Diagnose-Menü **Routing-Tabelle leeren …**. Der Punkt erscheint erst,
wenn der Node bei „Routing-Tabelle“ Einträge geliefert hat (dann ist er ein Repeater), und
fragt vor dem Senden nach. Das Gateway sendet `I_CHILDREN` (`10`) mit `C`; der Repeater löscht
nur die Routing-Einträge (Node-ID und übrige Einstellungen bleiben) und antwortet mit `OK`.
Danach liest das Gateway die Tabelle automatisch neu; sie ist dann leer oder enthält nur, was
der Repeater seither neu gelernt hat. Die Zeile **Tabelle leeren** in der Karte zeigt das
Ergebnis (`geleert`, `nicht erreichbar` oder `keine Antwort`). Nicht verwechseln mit
`I_DEBUG` `E`, das das ganze EEPROM löscht und gesperrt bleibt.

So läuft eine Abfrage:

- Das Gateway stellt die Anfragen in eine Warteschlange und sendet sie **nacheinander** aus dem
  MySensors-Loop (Core 1): immer nur eine offene Anfrage, bis zu 3 Sendeversuche im Abstand von
  150 ms (jeweils zusätzlich mit den automatischen nRF-Wiederholungen), dann bis zu 2,5 s
  Warten auf die Antwort.
- Nur so lassen sich die Antworten zuordnen: `I_SIGNAL_REPORT_RESPONSE` und `I_DEBUG` sagen
  nicht, welche Größe sie enthalten.
- **nicht erreichbar:** alle Sendeversuche ohne Funkquittung; die übrigen Werte dieses Nodes
  werden dann nicht mehr angefragt. **keine Antwort:** angekommen, aber keine Antwort in
  2,5 s (z. B. Node ohne `MY_SIGNAL_REPORT_ENABLED`/`MY_SPECIAL_DEBUG`).
- **Batterie-Nodes** schlafen und empfangen nur kurz nach ihrem Bericht. Sinnvoll abfragen
  lassen sich vor allem Nodes am Netzteil und Repeater.
- **Nicht vorgesehen:** `I_DEBUG` `E` löscht den MySensors-Bereich im EEPROM des Nodes und
  startet ihn neu. Die API lehnt diesen Code ab.
- Nur an einzelne Nodes (1–254), nicht per Broadcast. Die Werte liegen nur im RAM (max. 32
  Nodes) und sind nach einem Neustart des Gateways weg.
- Ohne Gateway-UI geht dasselbe per MQTT: `mygateway1-in/<node>/255/3/0/29` mit Payload `R!`,
  Antwort auf `mygateway1-out/<node>/255/3/0/31`.

### Web-API (UI)

- `GET /api/sensor-state` liefert den Sensor-Cache für den Sensor-Tab.
- `POST /api/sensor-toggle` schaltet `V_STATUS`-Sensoren (`node`, `sensor`, `state=0|1`).
- `POST /api/node-command` sendet freigegebene Internal-Kommandos (`node`, `type`). `type=28`/`29`
  mit `code` (z. B. `R!`, `V`) stellt eine einzelne Diagnose-Abfrage in die Warteschlange.
- `POST /api/node-diag-run` stellt Diagnose-Abfragen in die Warteschlange (`node`,
  `group=all|signal|debug|routes|clear-routes`).
- `GET /api/node-diag` liefert die Diagnose-Ergebnisse je Node, z. B.
  `{"24":{"values":{"R!":{"s":1,"v":-45,"t":"08:19:42"},"U":{"s":3,"t":"08:19:45"}},"pending":["M"],"routes":{"s":1,"t":"08:20:00","list":[[3,3],[103,24]]}}}`
  (`s`: 1 = Wert, 2 = nicht erreichbar, 3 = keine Antwort; `list`: `[Ziel, über]`).
  Nach `clear-routes` zusätzlich `"clear":{"s":1,"t":"..."}`.

## Konfiguration

Datei `credentials.h` im `src/`-Verzeichnis erstellen:

```cpp
#define MY_WIFI_SSID     "ssid"
#define MY_WIFI_PASSWORD "passwort"
const char *_token = "...";   // Pushover API-Token
const char *_user  = "...";   // Pushover User-Key
```

Feature-Flags in `src/config.h`:

```cpp
#define OTA        // OTA-Updates aktivieren
#define WWW        // Web-UI aktivieren (Port 80)
#define TELNET     // Telnet-Interface (Port 23)
#define NTP        // Zeitsynchronisation
#define PUSHOVER   // Pushover-Benachrichtigungen
```

## Build & Flash

**PlatformIO** (empfohlen):

```bash
pio run -e esp32_devkitc_serial_release
pio run -e esp32_devkitc_serial_release -t upload
pio run -e esp32_devkitc_ota_release -t upload
```

ESP32 (Debug-Profil):

```bash
pio run -e esp32_devkitc_serial_debug
pio run -e esp32_devkitc_serial_debug -t upload
```

ESP32 (OTA Debug-Profil):

```bash
pio run -e esp32_devkitc_ota_debug -t upload
```

**OTA manuell:**

```bash
python espota.py -d -i 192.168.x.x -f .pio/build/esp32_devkitc_ota_release/firmware.bin
```

**Seriell (esptool):**

```bash
ls /dev/cu.*
./esptool -vv -cd nodemcu -cb 115200 -cp /dev/cu.usbserial-XXXX -ca 0x00000 -cf firmware.bin
```

### PlatformIO-Umgebungen

| Umgebung | Beschreibung |
|----------|-------------|
| `esp32_devkitc_serial_release` | ESP32 DevKitC, seriell, optimierter Release-Build (Standard) |
| `esp32_devkitc_serial_debug` | ESP32 DevKitC, seriell, Debug-Build mit `MY_DEBUG` |
| `esp32_devkitc_ota_release` | ESP32 DevKitC, OTA, optimierter Release-Build |
| `esp32_devkitc_ota_debug` | ESP32 DevKitC, OTA, Debug-Build mit `MY_DEBUG` |

Kompatibilitäts-Aliase (zeigen auf Release):

- `esp32_devkitc_serial` -> `esp32_devkitc_serial_release`
- `esp32_devkitc_ota` -> `esp32_devkitc_ota_release`

## Monitoring / Crash-Erkennung

### `/healthz` Endpoint

Der Gateway stellt einen schlanken JSON-Endpoint bereit:

```text
GET /healthz
```

Felder: `boot_count`, `last_boot_epoch`, `reset_reason_code`, `reset_reason`, `reset_reason_raw`, `planned_restart_marker`, `uptime_s`, `heap`, `heap_frag`, `max_free_block`, `rssi`, `wifi_connected`, `sse_clients`.

### Langzeit-Monitoring mit `monitor_gateway.sh`

Das Skript `monitor_gateway.sh` läuft per Cron alle 5 Minuten und überwacht den Gateway ohne Claude-Token-Kosten:

```bash
# Pushover-Token in monitor_gateway.sh eintragen, dann:
crontab -e
# Zeile hinzufügen:
*/5 * * * * /Users/dirk/PlatformIO/MySensorsHA/GatewayESP32/monitor_gateway.sh
```

Bei erkanntem Absturz (`boot_count` gestiegen) werden automatisch gespeichert:

- `bootlog.txt` — Bootlog mit Reset-Grund
- `last_state.json` — Systemzustand vor dem Absturz (Heap, RSSI, Stack-Wasserzeichen)
- `coredump_info.txt` — IDF Core-Dump-Zusammenfassung (Crashed Task, Exception-Ursache, PC, Backtrace)
- `backtrace_decoded.txt` — dekodierter Backtrace (wenn ELF vorhanden)

Logs unter: `~/.gw_monitor/`

### Pre-Crash-Snapshot (RTC-Speicher)

Der Gateway schreibt alle 5 Minuten einen Snapshot in den **RTC-SRAM** des ESP32 (kein Flash, kein Verschleiß). Der RTC-SRAM überlebt Warm-Resets (Panic, Watchdog, `esp_restart()`), wird aber bei Stromausfall gelöscht.

Beim nächsten Boot nach einem Absturz (`ESP_RST_PANIC`, `ESP_RST_INT_WDT`, `ESP_RST_TASK_WDT`, `ESP_RST_WDT`) wird der Snapshot einmalig in `/last_state.json` auf SPIFFS geschrieben und per `GET /api/last-state` abrufbar.

Felder in `last_state.json`: `ts`, `epoch`, `uptime_s`, `heap`, `frag`, `max_block`, `rssi`, `wifi`, `sys_stack_hwm`, `mys_stack_hwm`

### Core-Dump (IDF Flash-Partition)

Bei einem Absturz speichert die ESP-IDF automatisch einen Core-Dump in der dedizierten `coredump`-Flash-Partition (64 KB, bereits in `min_spiffs.csv` vorhanden). Aktiviert durch `sdkconfig.defaults`:

```
CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH=y
CONFIG_ESP_COREDUMP_DATA_FORMAT_BIN=y
```

Beim nächsten Boot wird die Zusammenfassung (Crashed Task, Exception-Ursache, PC, Backtrace-Adressen) einmalig nach `/coredump_info.txt` geschrieben und per `GET /api/coredump` abrufbar. Die Flash-Partition wird danach gelöscht, um veraltete Daten zu vermeiden.

### Reboot-Diagnose und Stabilität

- Persistenter Boot-Zähler in `/boot_count.txt`
- Letzter Boot-Epoch in `/last_boot_epoch.txt`
- Geplanter Restart-Marker in `/last_restart_marker.txt` (wird beim nächsten Boot gelesen und anschließend gelöscht)
- Erweiterte Bootlog-Zeilen in `/bootlog.txt` mit:
  - `rst` (Reset-Text)
  - `rst_raw` (Roh-Reset-Info)
  - `planned` (z. B. `wifi-stack-recovery`, `wifi-reconnect-timeout-post-stage1`, `web-ui-reboot`)

WLAN-Recovery ist zweistufig umgesetzt:

1. Nach 5 Minuten ohne WLAN: harter WiFi-Stack-Reset (`WiFi.disconnect`, OFF/STA, neues `WiFi.begin`).
2. Falls weiterhin offline: Reboot nach dem nächsten Timeout-Fenster (derzeit 10 Minuten).

Damit sind ungeplante Abstürze besser von absichtlich ausgelösten Neustarts unterscheidbar.

**WLAN-Reconnect & statische IP (ab 2.4.1):**

- Der Arduino-/IDF-Auto-Reconnect ist deaktiviert (`WiFi.setAutoReconnect(false)`); alleiniger
  Reconnect-Pfad ist die getaktete Logik mit Backoff in `loop_Wifi()`. Hintergrund: An manchen
  APs (WPA2/WPA3-Mixed, schwaches Signal) führt wiederholter `AUTH_FAIL` sonst zu einem
  Busy-Loop des `wifi`-Tasks → IDF-**Task-Watchdog**-Reboot (`ESP_RST_TASK_WDT`).
- Statische IP über `WITH_STATIC_IP` in `src/config.h` (inkl. **DNS**, da NTP Hostnamen nutzt);
  auskommentieren = DHCP.
- Der ESP32 ist **2,4-GHz-only**. Wenn das Gateway am „falschen“ (entfernten) AP hängt, prüfen,
  ob der nähere AP/Repeater 2,4 GHz anbietet. Ohne Lock nimmt das Gateway den zuerst
  gefundenen AP; mit BSSID-Lock (Settings) verbindet es beim Start bzw. direkt nach dem Speichern
  gezielt mit diesem AP (Fallback auf beliebigen AP nach 45 s). Details: `PROJEKTDOKUMENTATION.md` §14.1.
- **WPA-Modus:** Mit einem WPA2/WPA3-Mixed-AP hatte das Gateway wiederholt `AUTH_FAIL` mit
  Task-Watchdog-Reboots, mit einem WPA2-only-AP (CCMP) läuft es stabil. Empfehlung: Gateway per
  BSSID-Lock an einen WPA2-only-AP binden.

### Dateizugriff auf SPIFFS

- `GET /fs` → listet Dateien als JSON
- `GET /fs?path=/bootlog.txt` → liefert die angeforderte Datei
- `GET /api/last-state` → Pre-Crash-Snapshot als JSON (nur nach Absturz vorhanden)
- `GET /api/coredump` → IDF Core-Dump-Zusammenfassung (nur nach Absturz vorhanden)

Pfadvalidierung ist aktiv (`/`-Pflicht, kein `..`).

### Externer Heartbeat (optional)

In `src/config.h` kann ein Outbound-Heartbeat aktiviert werden:

```cpp
// #define EXTERNAL_HEARTBEAT_URL "http://192.168.2.222:8080/mysensors/heartbeat"
#define EXTERNAL_HEARTBEAT_INTERVAL_MS 60000UL
```

Wenn `EXTERNAL_HEARTBEAT_URL` gesetzt ist, sendet der Gateway regelmäßig einen kleinen HTTP-POST mit Boot-/Heap-/WiFi-Metadaten.

#### Minimaler Python-Receiver (Flask)

Datei: `tools/heartbeat_server.py`

Start auf dem Smarthome-Server:

```bash
python3 -m pip install flask
HB_BIND_HOST=192.168.2.222 HB_BIND_PORT=18080 python3 tools/heartbeat_server.py
```

Verfügbare Endpoints:

- `POST /mysensors/heartbeat` (vom ESP)
- `GET /mysensors/heartbeat/latest?host=GatewayESP32Wroom`
- `GET /mysensors/heartbeat/history?limit=50`
- `GET /healthz`

#### Als systemd-Service

Service-Template: `tools/mysensors-heartbeat.service`  
Env-Template: `tools/mysensors-heartbeat.env.example`

```bash
sudo cp tools/mysensors-heartbeat.service /etc/systemd/system/
sudo cp tools/mysensors-heartbeat.env.example /etc/default/mysensors-heartbeat
```

Dann in `/etc/systemd/system/mysensors-heartbeat.service` den Projektpfad (`/opt/GatewayESP32`) anpassen.

```bash
sudo systemctl daemon-reload
sudo systemctl enable --now mysensors-heartbeat
sudo systemctl status mysensors-heartbeat
```

### Monit: Reboot-Erkennung (nicht nur Down)

Zusätzlich zum HTTP-Alive-Check kann Monit den `boot_count` überwachen:

```monit
CHECK PROGRAM mysensorsgw_bootcount WITH PATH "/usr/local/bin/check-mysensorsgw-bootcount.sh"
  IF STATUS != 0 FOR 2 CYCLES THEN EXEC "/etc/monit/alert-ntfy.sh 'mysensorsGW reboot' 'boot_count geändert'"
```

Beispiel `check-mysensorsgw-bootcount.sh`:

```bash
#!/usr/bin/env bash
set -euo pipefail
STATE="/var/lib/monit/mysensorsgw.bootcount"
URL="http://192.168.2.211/healthz"

boot_count="$(curl -fsS "$URL" | sed -n 's/.*"boot_count":\([0-9]\+\).*/\1/p')"
[[ -n "$boot_count" ]]

if [[ -f "$STATE" ]]; then
  old="$(cat "$STATE")"
  echo "$boot_count" > "$STATE"
  [[ "$boot_count" == "$old" ]] && exit 0 || exit 1
fi

echo "$boot_count" > "$STATE"
exit 0
```

## Hardware

### LED-Belegung

| LED | Farbe | Bedeutung |
|-----|-------|-----------|
| RX | grün | Blinkt bei empfangener Funknachricht |
| TX | gelb | Blinkt bei gesendeter Funknachricht |
| ERR | rot | Blinkt schnell bei Übertragungsfehler/CRC-Fehler |

### nRF24L01+ Verkabelung (ESP32)

| nRF24L01+ | ESP32 GPIO | Hinweis |
|-----------|------------|---------|
| VCC | 3V3 | stabile 3.3V Versorgung verwenden |
| GND | GND | gemeinsamer Massebezug |
| CE | GPIO17 | entspricht `MY_RF24_CE_PIN` |
| CSN/CS | GPIO5 | entspricht `MY_RF24_CS_PIN` |
| SCK | GPIO18 | SPI SCK |
| MISO | GPIO19 | SPI MISO |
| MOSI | GPIO23 | SPI MOSI |

> **Wichtig – Stützkondensator:** Einen **10–47 µF**-Elko (gern zusätzlich 100 nF) direkt an
> **VCC↔GND** des nRF24L01+ setzen. Die TX-Stromspitzen des Funkmoduls können sonst zusammen mit
> dem WLAN-Sendebetrieb den 3,3-V-Rail einbrechen lassen → **Brownout**. Symptom: schnelle
> `POWERON_RESET`-Schleife im ROM-Bootloader (wiederholtes `rst:0x1` / `try 0x400805e4`, keine
> App-Ausgabe) und/oder instabile WLAN-Assoziation. Außerdem auf eine belastbare Stromquelle
> achten (nicht an einem schwachen/throttelnden USB-Port betreiben). Siehe
> `PROJEKTDOKUMENTATION.md` §14.1.

## Ressourcen

- [MySensors ESP32 Gateway](https://www.mysensors.org/build/esp32_gateway)
- [MySensors Advanced Gateway](https://www.mysensors.org/build/advanced_gateway)
- [ESP32 DevKitC](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/hw-reference/esp32/get-started-devkitc.html)
- [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer)
