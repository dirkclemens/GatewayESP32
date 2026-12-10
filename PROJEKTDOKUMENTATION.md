# Projektdokumentation: GatewayESP32

## 1. Projektüberblick

`GatewayESP32` ist ein MySensors-WLAN-Gateway für ESP32, das RF24-Funksensordaten ins IP-Netz überführt und eine lokale Betriebs-/Diagnoseoberfläche bereitstellt.

Hauptfunktionen:
- MySensors Gateway (ESP32, RF24)
- Web-Oberfläche mit Server-Sent Events (Live-Updates)
- Sensor-Schalten in der Web-UI für `V_STATUS`-Childs
- Node-Context-Menü für MySensors Internal-Kommandos (inkl. Broadcast über Node-ID 255)
- Telnet-Ausgabe für Live-Logs
- OTA-Update-Unterstützung
- NTP-Zeitsynchronisierung
- Pushover-Benachrichtigung bei Heap < 10 KB
- Persistentes Bootlog in SPIFFS
- ARC-Statistik (Automatic Retries Count) für Funkqualität
- Langzeit-Crash-Monitoring: RTC-Speicher-Snapshot + IDF Core-Dump-Erfassung

## 2. Hardware- und Software-Basis

- MCU:
  - ESP32 (bei aktivem Build-Flag `USE_ESP32`)
- Zielboards:
  - `esp32dev` (Environment-Familie `esp32_devkitc_*`)
- Funk: nRF24L01+ über `MY_RADIO_RF24`
- Framework: Arduino
- Buildsystem: PlatformIO

Wichtige Plattformbindung:
- ESP32: `espressif32@6.10.0`

## 3. Build- und Deployment-Konfiguration

Datei: `platformio.ini`

### 3.1 Umgebungen
- `esp32_devkitc_serial_release` (Default)
- `esp32_devkitc_serial_debug`
- `esp32_devkitc_ota_release`
- `esp32_devkitc_ota_debug`
- Kompatibilitäts-Aliase:
  - `esp32_devkitc_serial` -> `esp32_devkitc_serial_release`
  - `esp32_devkitc_ota` -> `esp32_devkitc_ota_release`

### 3.2 Relevante Einstellungen
- Dateisystem: SPIFFS (Partition `min_spiffs.csv`, inkl. 64 KB `coredump`-Partition)
- `build_type`: `release` und `debug` getrennt je Profil
- `board_build.sdkconfig = sdkconfig.defaults` (aktiviert IDF Core-Dump-to-Flash in allen Environments)
- Bibliotheken:
  - `MySensors@>=2.3.2`
  - `AsyncTCP`
  - `ESP Async WebServer`
- Monitor-Baudrate: `115200`
- `MQTT_MAX_PACKET_SIZE`: `512`

### 3.3 OTA
- OTA ist per Makro aktiv (`OTA` in `src/config.h`)
- Beispielskript: `otaupload.sh`

## 4. Feature-Toggles und zentrale Konfiguration

Datei: `src/config.h`

Aktivierte Funktionen (Compile-Time):
- `OTA`
- `WWW`
- `TELNET`
- `NTP`
- `PUSHOVER`

Weitere zentrale Konstanten:
- Softwareversion: `__SWVERSION__ = "2.4.1"`
- Web-Port: `80`
- Telnet-Port: `23`
- Zeitzone: CET/CEST via `TZ_INFO`
- NTP-Serverliste in `NTP_SERVER[]`

## 5. Zugangsdaten / Secrets

Das Projekt erwartet außerhalb des Repo-Baums eine Datei:
- `../../credentials.h` (relativ zu `src/main.cpp`)

Benötigte Inhalte laut `readme.md`:
- `MY_WIFI_SSID`
- `MY_WIFI_PASSWORD`
- `_token` (Pushover)
- `_user` (Pushover)

Hinweis: Secrets sind korrekt aus dem Repository ausgelagert.

## 6. Laufzeitarchitektur

### 6.1 Hauptmodule
- `src/main.cpp`
  - Gateway-Konfiguration (MySensors-Makros)
  - Setup/Loop-Lebenszyklus
  - Verarbeitung eingehender MySensors-Nachrichten (`receive`)
  - Statistik/ARC-Erfassung
  - OTA-/NTP-/WiFi-/Telnet-Loopteile
- `src/WebServer.cpp`
  - Async-Webserver
  - EventSource `/events`
  - HTTP-Endpunkte (`/`, `/stats`, `/bootlog.txt`, etc.)
- `src/common.cpp/.h`
  - Debug-Logging-Helfer
  - Zeitformatierung
  - Speichergrößenformatierung
- `src/uptime.cpp/.h`
  - Runtime/Uptime-Funktionen
  - Bootzeitstempel
- `src/mysensors_types.h`
  - Tabellen für MySensors Command/Type/Unit-Namen
- `src/node_diag.cpp/.h`
  - Node-Diagnose: Warteschlange je Node, Senden nacheinander aus `nodeDiagLoop()` (Core 1),
    Zuordnung der Antworten (Signal Report, `I_DEBUG`, Routing-Tabelle)
  - thread-sicher per `portMUX` (Einreihen und Lesen im Webserver auf Core 0)

### 6.2 Ablauf in `setup()`
1. MySensors-Task-Handle sichern (`gMySensorsTaskHandle = xTaskGetCurrentTaskHandle()`)
2. Reset-Information erfassen (`gResetReasonCode`, `gResetReasonRaw`)
3. Optional WLAN-Setup (nur bei `MY_CORE_ONLY`)
4. Telnet-Server starten
5. NTP initialisieren (`configTime`)
6. Webserver initialisieren
7. OTA initialisieren
8. SPIFFS mounten (`gatewayFsBegin()`)
9. Boot-/Restart-Metadaten laden (`/boot_count.txt`, `/last_boot_epoch.txt`)
10. Geplanten Restart-Marker lesen und löschen (`consumeLastRestartMarker()`)
11. RTC-Snapshot auf Crash-Boot prüfen und ggf. nach `/last_state.json` schreiben (`consumeRtcSnapshot()`)
12. IDF Core-Dump aus Flash-Partition lesen und nach `/coredump_info.txt` schreiben (`readAndSaveCoreDump()`)
13. Statistiken initialisieren
14. Bootzeit setzen
15. Bootlog in `/bootlog.txt` fortschreiben

### 6.3 Ablauf in `loop()`
- CPU-Zykluszeit erfassen
- Watchdog-freundliche `delay/yield`
- Tageswechsel erkennen und Tageszähler zurücksetzen
- WLAN-Reconnect, falls getrennt (zweistufige Recovery)
- Webserver-/Telnet-/NTP-/OTA-Loopteile bedienen
- Jede Sekunde:
  - Heap/Fragmentierung und Timingdaten erzeugen
  - Live-Debug/Event aktualisieren
  - Statusinfo für Web-UI aktualisieren
  - Pushover-Alarm bei Heap < 10 KB (10240 Bytes)
- Alle 5 Minuten:
  - RTC-SRAM-Snapshot schreiben (`writeLastStateSnapshot()`) — kein Flash-I/O, kein Verschleiß
- Alle 15 Minuten:
  - Heartbeat senden
  - Uptime senden
  - ARC-Statistik senden

WLAN-Recovery-Strategie:
- Stage 1: nach 5 Minuten ohne WLAN wird der WiFi-Stack hart neu initialisiert.
- Stage 2: bleibt WLAN danach weiterhin aus, wird nach dem Timeout-Fenster rebootet.
- Geplante Neustarts werden als Marker persistiert und beim nächsten Boot ausgewertet.

## 7. MySensors-Integration

### 7.1 Gateway-Modus
- Standard: `MY_GATEWAY_ESP32`
- Optional (kommentiert): MQTT-Gateway (`WITH_MQTT`)

### 7.2 Netzwerk
- Gateway-Port (IP-Gateway): `5003`
- Max. Clients: `MY_GATEWAY_MAX_CLIENTS 4`
- **Statische IP** (seit 2.4.1): Feature-Flag `WITH_STATIC_IP` in `src/config.h`
  (IP/Gateway/Subnetz + **DNS**). `applyStaticIpConfig()` wird in `before()` (vor der
  ersten MySensors-Verbindung) und am Anfang von `beginWifiConnect()` (Re-Apply nach
  einem `WiFi.mode(WIFI_OFF)`-Recovery-Zyklus, der die IP-Konfiguration löscht) gesetzt.
  DNS ist zwingend, weil die `NTP_SERVER[]`-Einträge Hostnamen sind. Flag auskommentieren = DHCP.
- **Reconnect-Strategie:** Der Arduino-/IDF-eigene Auto-Reconnect ist deaktiviert
  (`WiFi.setAutoReconnect(false)` + `WiFi.persistent(false)` in `setupWifiEventLogging()`).
  Damit ist die getaktete, mit Backoff versehene Logik in `loop_Wifi()`/`beginWifiConnect()`
  alleiniger Reconnect-Pfad (Hintergrund: Task-WDT-Reboots durch AUTH_FAIL, siehe §14).
- **BSSID-Lock** (optional, über Settings-UI): pinnt auf eine feste AP-BSSID, persistiert in
  `/wifi_repeater_bssid.txt`. Greift auch für den Erstverbindungsaufbau (gesteuerter Reconnect
  nach dem MySensors-Connect, siehe §14.1) und sofort nach dem Speichern. Ist der gesperrte AP
  45 s (`CFG_WIFI_BSSID_LOCK_FALLBACK_MS`) nicht erreichbar, wird bis zum nächsten erfolgreichen
  Connect jeder AP der SSID zugelassen. Der ESP32 ist 2,4-GHz-only — eine 5-GHz-BSSID ist nie
  erreichbar.
- **AP-Auswahl:** Ohne Lock nimmt der ESP32 (Fast-Scan) den *ersten* gefundenen AP der SSID —
  im Fritz-Mesh mit gleichem Kanal praktisch Zufall. Mit Lock übergibt `main.cpp` die BSSID über
  `#define MY_WIFI_BSSID getWifiConnectBssid()` auch an das `WiFi.begin()` der MySensors-Bibliothek,
  die bei fehlender Verbindung etwa sekündlich selbst neu verbindet. **Kein
  `WIFI_ALL_CHANNEL_SCAN` verwenden:** Der Vollscan dauert >1 s, wird durch jedes `WiFi.begin()`
  der Bibliothek neu gestartet und wird nie fertig (Gateway blieb nach OTA offline).

### 7.3 Inclusion/LED
- Inclusion-Feature aktiv
- Inclusion-Button-Feature aktiv
- Dauer: 60 Sekunden
- LED-Blinking konfiguriert (`MY_DEFAULT_ERR_LED_PIN`, `MY_DEFAULT_RX_LED_PIN`, `MY_DEFAULT_TX_LED_PIN`)

### 7.4 Präsentierte Childs
- `CHILD_ID_UPTIME` (`S_INFO`)
- `SENSOR_ID_ARC=98` als `S_CUSTOM` für ARC-JSON

### 7.5 Empfangsverarbeitung
In `receive(const MyMessage&)` werden Nachrichten:
- nach Command-Typ dekodiert (`C_PRESENTATION`, `C_SET`, `C_INTERNAL`, ...)
- Payload typgerecht formatiert
- auf Telnet ausgegeben
- als JSON-artiges Event `messagesjson` an die Web-UI gesendet

## 8. Weboberfläche und HTTP-Endpunkte

Implementierung: `src/WebServer.cpp`, UI-Assets in `src/index.h`, `src/style_css.h`, `src/svg_gz.h`.

### 8.1 Transport
- Server-Sent Events über `GET /events`
- Event-Typen:
  - `debug`
  - `info`
  - `indicator`
  - `led`
  - `messagesjson`

UI-Struktur (5 Tabs):
- Messages
- Sensors
- Settings (inkl. Node-Namen und Laufzeit-Settings)
- Info
- Debug

### 8.2 Endpunkte
- `GET /`:
  - Hauptseite (Live-Messages + Info-Tab)
- `GET /style.css`:
  - Styles aus PROGMEM
- `GET /favicon.ico`, `GET /mask-icon.svg`:
  - komprimierte Assets aus PROGMEM
- `GET /stats`:
  - Textstatus mit System-, WLAN-, Flash-, Heap-, FS- und Bootlog-Informationen
- `GET /healthz`:
  - JSON-Status inkl. `boot_count`, `reset_reason`, `reset_reason_raw`, `planned_restart_marker`, `heap`, `heap_frag`, `max_free_block`, WiFi, RSSI
- `GET /bootlog.txt`:
  - Inhalt des Bootlogs aus SPIFFS
- `GET /api/last-state`:
  - Pre-Crash-Snapshot als JSON aus `/last_state.json` (404 wenn kein Absturz seit letztem Boot)
- `GET /api/coredump`:
  - IDF Core-Dump-Zusammenfassung aus `/coredump_info.txt` (404 wenn kein Absturz seit letztem Boot)
- `GET /wipe`:
  - löscht `/bootlog.txt`
- `GET /reconnect`:
  - WLAN-Reconnect
- `POST /reboot`:
  - setzt Reboot-Flag, tatsächlicher Reboot erfolgt im Loop
- `GET /api/web-settings`, `POST /api/web-settings`:
  - Laufzeit-Settings (Debug, Live-Updates, Telnet, OTA, UI-Intervall)
- `GET /api/node-names`, `POST /api/node-name`:
  - Node-Namen lesen/schreiben
- `GET /api/sensor-state`:
  - Letzte Sensorwerte für den Sensor-Tab
- `POST /api/sensor-toggle`:
  - Schaltet `V_STATUS`-Sensoren (`node`, `sensor`, `state=0|1`)
- `POST /api/node-command`:
  - Sendet freigegebene Internal-Kommandos (`node`, `type`, optional `code`)
  - Freigegebene `type`-Werte:
    - `13` (`I_REBOOT`)
    - `19` (`I_PRESENTATION`)
    - `20` (`I_DISCOVER_REQUEST`)
    - `18` (`I_HEARTBEAT_REQUEST`)
    - `28` (`I_DEBUG`), `code` = `V`, `M`, `F` oder `R`
    - `29` (`I_SIGNAL_REPORT_REQUEST`), `code` = `R!`, `U`, `T` oder `P` (ohne `code`: `R!`)
  - `28`/`29` werden nicht direkt gesendet, sondern in die Diagnose-Warteschlange gestellt
    (Antwort `{"ok":true,"queued":<Maske>}`); nur Nodes 1–254, andere Codes → 400.
    `I_DEBUG` `E` (EEPROM löschen) ist absichtlich nicht freigegeben.
- `POST /api/node-diag-run`:
  - `node`, `group` = `all` (R! U T P V M F), `signal` (R! U T P), `debug` (V M F), `routes` (R),
    `clear-routes` (C: `I_CHILDREN` `C`, danach automatisch R)
  - 503, wenn alle 32 Diagnose-Plätze belegte Abfragen haben
- `GET /api/node-diag`:
  - je Node `values` (Code → `s` 1 Wert / 2 nicht erreichbar / 3 keine Antwort, `v`, `t`),
    `pending` (wartend oder laufend), bei Routing-Abfragen `routes` (`s`, `t`, `list` mit `[Ziel, über]`),
    nach dem Leeren `clear` (`s`, `t`)

### 8.3 Frontend-Verhalten
- EventSource empfängt Live-Daten
- `messagesjson` wird in eine tabellarische Ansicht umgewandelt
- Ringpuffer (JavaScript CircularQueue) für die letzten 30 Meldungen
- Die Info-Ansicht ist konsolidiert: MQTT-/Client-Infos werden direkt in den Info-Block integriert (kein separater Clients-Bereich)
- Im Sensor-Tab:
  - Switches nur für `V_STATUS`/`V_LIGHT`
  - **keine** Switches für `V_LIGHT_LEVEL` (`S_LIGHT_LEVEL`)
  - Node-Context-Menü je Karte (Reboot/Presentation/Discover/Heartbeat, Bereich „Diagnose“)
  - Diagnose-Ergebnisse unten in der Node-Karte, einklappbar (Standard eingeklappt, Zustand je
    Node in `localStorage` unter `diagOpen`, eine neue Abfrage klappt auf); neu geladen bei eingehendem `I_DEBUG`/
    `I_SIGNAL_REPORT_RESPONSE` (SSE `messagesjson`) und jede Sekunde, solange `pending` nicht leer ist
  - zusätzliche Karte `#255 Gateway / Broadcast` für Kommandos an alle Nodes
  - Context-Menü mit Viewport-Best-Fit (Flip nach oben/seitlich, Clamping und Scroll bei wenig Platz)

### 8.4 MySensors-Command-Mapping (Node-Context-Menü)

Nachrichtenformat:

```text
<nodeId>;255;3;0;<type>;
```

Zuordnung:

- Reboot: `<nodeId>;255;3;0;13;`
- Presentation: `<nodeId>;255;3;0;19;`
- Discover: `<nodeId>;255;3;0;20;`
- Heartbeat: `<nodeId>;255;3;0;18;`

Broadcast an alle Nodes erfolgt mit `nodeId=255`.

### 8.5 Node-Diagnose (Signal Report und `I_DEBUG`)

Voraussetzung im Node: `MY_SIGNAL_REPORT_ENABLED` bzw. `MY_SPECIAL_DEBUG`. Nachricht:
`<nodeId>;255;3;0;<29|28>;<code>`.

Menü **Diagnose** in jeder Node-Karte:

| Menüpunkt | fragt ab |
|---|---|
| Alle Werte abfragen | Funk- und Prozessorwerte (`R!`, `U`, `T`, `P`, `V`, `M`, `F`) |
| Funkwerte (Signal Report) | `R!`, `U`, `T`, `P` (braucht `MY_SIGNAL_REPORT_ENABLED`) |
| Prozessorwerte (Debug) | `V`, `M`, `F` (braucht `MY_SPECIAL_DEBUG`) |
| Routing-Tabelle | `R` (braucht `MY_SPECIAL_DEBUG`, nur Repeater) |
| Routing-Tabelle leeren … | `I_CHILDREN` (`10`) `C`; nur sichtbar, wenn der Node schon Routing-Einträge geliefert hat; mit Rückfrage |

| Zeile in der Karte | Anfrage | Bedeutung |
|---|---|---|
| Funkstrecke | `29` `R!` | Der Node schickt eine Testnachricht an seinen Parent und meldet deren Ersatz-RSSI. Das nRF24 misst kein RSSI; MySensors rechnet die Wiederholungen um (−29 dBm = 0, −104 dBm = 15). Anzeige z. B. `-45 dBm (2 Wdh.)`. |
| Verbindungsqualität | `29` `U` | Mittelwert der Verbindung zum Parent (dBm, gleiche Skala) |
| Sendeleistung | `29` `T` + `P` | eingestellte Sendeleistung, z. B. `0 dBm · 100 %` (PA MAX) |
| Prozessorspannung | `28` `V` | Versorgungsspannung am Prozessor (mV, angezeigt in V) |
| Freier Speicher | `28` `M` | freier RAM in Byte |
| Taktfrequenz | `28` `F` | 1/10 MHz, angezeigt in MHz |
| Leitet weiter an | `28` `R` | Routing-Tabelle, nur Repeater, eigener Menüpunkt (siehe unten) |

Routing-Tabelle: je Eintrag eine `I_DEBUG`-Nachricht mit 2 Byte `P_CUSTOM` (Ziel, über), im
Abstand von 200 ms. `Ziel == über`: Node hängt direkt am Repeater.

Routing-Tabelle leeren: MySensors lernt Routen in `transportProcessMessage()` (Eintrag
`sender → last`, wenn `last` nicht der Parent ist), speichert sie im EEPROM und löscht sie nie
von selbst. `I_CHILDREN` `C` ruft im Node `transportClearRoutingTable()` auf (nur
`MY_REPEATER_FEATURE`), der Node antwortet mit `I_CHILDREN` `OK`. Das EEPROM sonst bleibt
unberührt (anders als `I_DEBUG` `E`). Code `C` ist Bit 8 der Warteschlange (Masken deshalb
`uint16_t`); nach `OK` setzt `nodeDiagRecordClear()` die gespeicherten Routen zurück und stellt
`R` neu in die Warteschlange. Ohne `OK` in 2,5 s: „keine Antwort“ (z. B. kein Repeater).

Ablauf im Gateway (`src/node_diag.cpp`):

1. Web-API (Core 0) setzt Bits in der Warteschlange des Nodes (`nodeDiagEnqueue`), sendet nichts.
2. `nodeDiagLoop()` im MySensors-Loop (Core 1) nimmt reihum den nächsten Code und sendet ihn
   mit `sendInternalNodeCommand()`. Immer nur **eine** offene Anfrage im ganzen Gateway.
3. Sendeversuch ohne Funkquittung: bis zu 3 Versuche, 150 ms Abstand. Danach Status
   „nicht erreichbar“ für diesen und alle wartenden Codes des Nodes.
4. `receive()` übergibt `I_SIGNAL_REPORT_RESPONSE` (31) und `I_DEBUG` (28) an
   `recordNodeDiagMessage()`, `I_CHILDREN` (10) an `recordNodeClearMessage()`; passt die Antwort zur offenen Anfrage (Node und Typ), ist sie
   erledigt. Sonst nach 2,5 s Status „keine Antwort“.
5. Routing-Tabelle: Einträge werden gesammelt; fertig nach 1,5 s ohne neuen Eintrag
   (höchstens 3 s Warten auf den ersten).
6. Zwischen zwei Anfragen 60 ms Pause.

Antworten ohne passende offene Anfrage (z. B. von anderen Controllern per MQTT angestoßen)
werden nicht gespeichert, laufen aber wie jede Nachricht über MQTT und den Nachrichten-Tab.

Grenzen: max. 32 Nodes und 32 Routen je Repeater, nur RAM. Batterie-Nodes antworten nur im
smartSleep-Fenster.

## 9. Dateisystem (SPIFFS)

Verwendung:
- Persistentes Bootlog: `/bootlog.txt`
- Bootzähler: `/boot_count.txt`
- Letzter Bootzeitpunkt: `/last_boot_epoch.txt`
- Persistenter Restart-Marker: `/last_restart_marker.txt`
- Node-Namen-Template: `/nodes.json`
- WiFi-Tuning: `/wifi_repeater_bssid.txt`, `/wifi_authfail_backoff_ms.txt`
- **Pre-Crash-Snapshot: `/last_state.json`** — wird einmalig beim Boot nach einem Absturz aus dem RTC-SRAM geschrieben; während Normalbetrieb nicht vorhanden
- **Core-Dump-Zusammenfassung: `/coredump_info.txt`** — wird einmalig beim Boot nach einem Absturz aus der IDF-Flash-Partition geschrieben; während Normalbetrieb nicht vorhanden
- Diagnoseausgabe via `/stats`
- Lesen/Löschen via Web-Endpunkte

Wichtige Nebenwirkung:
- OTA-Start ruft `SPIFFS.end()` auf (sauber vor Updatevorgang)

RTC-SRAM (kein SPIFFS):
- `gRtcSnapshot` (`RTC_DATA_ATTR`) — alle 5 Minuten aktualisierter Systemzustand; überlebt Warm-Resets, wird bei Stromausfall gelöscht

## 10. Benachrichtigungen (Pushover)

- HTTPS-POST an `https://api.pushover.net/1/messages.json`
- TLS-Client mit `setInsecure()`
- Trigger im Sekundentakt bei niedrigem Heap (< 10 KB = 10240 Bytes, mit Anti-Spam-Flag)

## 11. Logging und Diagnose

### 11.1 Serielle/Telnet-Ausgabe
- `telnetOut` spiegelt optional auf Serial + Telnet
- Umfangreiche Debugfunktionen in `common.cpp` (mit Icon-Präfixen)

### 11.2 Laufzeit-/Speicherdaten
Regelmäßig publiziert:
- Runtime/Uptime
- Heap-Größe, Fragmentierung, größter freier Block
- Zykluszeit (`micros`-basierte Delta-Messung)

### 11.3 ARC-Statistik
- Ermittlung über `transportHALGetSendingRSSI()`-basierte Retry-Schätzung
- Kennzahlen:
  - `P` Pakete
  - `R` Retries
  - `S` Erfolgsrate in %
- Versand als JSON-String, z. B. `{P:100,R:10,S:90}`

## 12. Verzeichnisstruktur (relevant)

- `src/main.cpp`: Hauptlogik
- `src/WebServer.cpp/.h`: Async-Webserver + SSE
- `src/common.cpp/.h`: Utils/Debug
- `src/uptime.cpp/.h`: Uptime/Boottime
- `src/config.h`: Feature-Makros, Ports, Version, NTP
- `src/mysensors_types.h`: Mappingtabellen für MySensors
- `src/node_diag.cpp/.h`: Node-Diagnose (Signal Report, `I_DEBUG`)
- `src/index.h`: HTML + JS (PROGMEM)
- `src/style_css.h`: CSS (PROGMEM)
- `src/svg_gz.h`: komprimierte SVG-Assets
- `platformio.ini`: Build- und Uploadprofile
- `sdkconfig.defaults`: IDF-Konfiguration (aktiviert Core-Dump-to-Flash)
- `monitor_gateway.sh`: Langzeit-Crash-Monitor (Cron, CSV-Logging, Crash-Artefakte, Backtrace-Dekodierung)
- `readme.md`: Kurzanleitung/Wiring
- `otaupload.sh`: OTA-Helferskript
- `data/`, `static/`: Asset-Quellen/Varianten für Webinhalte

## 13. Betriebshinweise

- Das Projekt ist stark compile-time-gesteuert (Makros). Änderungen an Features erfolgen primär über `src/config.h` und MySensors-Makros in `src/main.cpp`.
- Die Weboberfläche ist vollständig eingebettet (PROGMEM) und benötigt keine externen Webdateien zur Laufzeit.

## 14. Bekannte technische Auffälligkeiten

- Das Projekt unterstützt derzeit ESP32-Zielplattformen mit getrennten Debug-/Release-Profilen (`esp32_devkitc_serial_*`, `esp32_devkitc_ota_*`).
- Bei sehr großer Info-/Debug-Ausgabe kann die UI-Last steigen; daher sind Live-Updates und Debug einzeln schaltbar.
- Einige Texte sind gemischt Deutsch/Englisch; für Teamwartung wäre einheitliche Sprache sinnvoll.
- Core-Dump-Backtrace-Adressen sind nur mit dem passenden ELF-File dekodierbar (`.pio/build/.../firmware.elf`). Das `monitor_gateway.sh`-Skript übernimmt dies automatisch via `xtensa-esp32-elf-addr2line`.
- Der Core-Dump (`CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH`) erfordert einen vollständigen Rebuild nach Änderung von `sdkconfig.defaults`, da die IDF-Komponente neu konfiguriert werden muss.
- Hinweis: `board_build.sdkconfig = sdkconfig.defaults` ist auf der Standard-Plattform `espressif32 @ 6.10.0` (vorkompilierter Arduino-Core) wirkungslos; die `sdkconfig.defaults` wird dort nicht angewandt. `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH` ist im Arduino-Core ohnehin standardmäßig aktiv.

### 14.1 WLAN-Stabilität, Task-Watchdog und Stromversorgung (Analyse 06/2026)

- **Task-Watchdog-Reboots durch AUTH_FAIL:** An einem WPA2/WPA3-Mixed- bzw. schwach
  versorgten/empfangenen AP scheitert die ESP32-Assoziation zeitweise mit Disconnect-Reason
  202 (AUTH_FAIL). Der IDF-`wifi`-Task belegt dann Core 0 und lässt `IDLE0` verhungern → der
  IDF-**Task-Watchdog** rebootet (`esp_reset_reason() == 6 == ESP_RST_TASK_WDT`). Da das
  Monitoring nur alle 5 min pollt, wirkte das wie „alle 5 Minuten“, real ~alle 15–35 s.
  Gegenmaßnahme: Arduino-Auto-Reconnect deaktiviert (§7.2). Beste Abhilfe: WPA2-only-AP,
  stabile Versorgung, starkes Signal.
- **Brownout / Stromversorgung:** Bei marginaler Versorgung rebootet das Gateway in einer
  schnellen `POWERON_RESET`-Schleife bereits im ROM-Bootloader (vor der App), erkennbar an
  wiederholtem `rst:0x1` bzw. `try 0x400805e4` ohne App-Ausgabe. Ein `POWERON_RESET` (rst:0x1)
  ist ein Hardware-Reset — im Gegensatz zu einem Software-Crash (`rst:0xc`/`SW_CPU_RESET`).
  Ursache ist ein Spannungseinbruch beim Hochfahren von CPU (240 MHz) und Funk. Test: per
  esptool im Download-Modus ist der Chip stabil, nur im Run-Modus bricht er ein. Abhilfe:
  belastbare Stromquelle und **Stützkondensator am nRF24L01+** (10–47 µF direkt an VCC/GND).
  Ein einbrechender 3,3-V-Rail verschlechtert zusätzlich die WLAN-Assoziation.
- **BSSID-Lock beim Erstverbindungsaufbau (behoben):** Der erste WLAN-Connect erfolgt durch
  die MySensors-Bibliothek ohne BSSID; der Lock aus `beginWifiConnect()` wirkte früher nur bei
  einem firmware-getriebenen Reconnect, `/reconnect` nutzte `WiFi.reconnect()` und ignorierte
  ihn ebenfalls. Folge war, dass das Gateway an einem entfernten AP (RSSI ≈ −71 dBm) hängen
  blieb, obwohl der Repeater fritzi-unten 1,5 m daneben stand. Jetzt: (1) die BSSID wird in `before()` geladen und per
  `MY_WIFI_BSSID`-Hook auch dem `WiFi.begin()` der MySensors-Bibliothek mitgegeben (Erstverbindung
  und deren sekündliche Reconnect-Versuche), (2) `processWifiSteerRequests()` prüft nach dem ersten
  Connect und nach dem Speichern einer BSSID, ob `WiFi.BSSID()` dem Lock entspricht, und trennt
  sonst die Verbindung, sodass `beginWifiConnect()` mit Lock neu verbindet, (3) `/reconnect`
  läuft über denselben Pfad. Fallback auf beliebigen AP nach 45 s bzw. 3× AUTH_FAIL. **Hinweis zu Fritz-BSSIDs:** BSSIDs,
  die sich nur im ersten Oktett unterscheiden (z. B. `F0:…` vs. `F6:…` bei identischen
  restlichen 5 Oktetten), gehören zum *selben* Fritz-Gerät (unterschiedliche Bänder/SSIDs) —
  nicht zu Box vs. Repeater. Die richtige BSSID zeigt die Fritz!Box unter Heimnetz → Mesh
  (2,4-GHz-Funkeinheit des Repeaters).
- **Einschränkung des Fallbacks:** Der 45-s-Fallback greift nur, solange *keine* Verbindung
  besteht. Ist der gesperrte AP gerade noch assoziierbar, aber unbrauchbar schwach (beobachtet:
  −91 dBm, kein Datenverkehr, Status trotzdem `WL_CONNECTED`), bleibt das Gateway dort. Den Lock
  nur auf einen AP setzen, der am Aufstellort sicher stark empfangen wird.
- **Ausfall nach OTA am 03.12.2026 (behoben, Lehre):** Ein erster Ansatz setzte in `before()`
  `WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN)` (stärksten AP wählen). Danach kam das Gateway nicht
  mehr ins WLAN und musste per USB neu geflasht werden. Grund: Die MySensors-Bibliothek ruft bei
  fehlender Verbindung etwa **jede Sekunde** auf Core 1 selbst `WiFi.begin()` auf
  (`gatewayTransportAvailable()` → `gatewayTransportInit()`); ein Vollscan dauert länger, wird
  ständig neu gestartet und endet nie. Deshalb: Fast-Scan beibehalten, AP-Wahl über den
  `MY_WIFI_BSSID`-Hook, und **WLAN-Änderungen, die den Verbindungsaufbau betreffen, vor einem OTA
  an einem per USB angeschlossenen Board testen** — scheitert der Connect, ist kein OTA mehr möglich.
- **WPA2/WPA3-Mixed vs. WPA2-only (Beobachtung 12/2026):** Am AP `F0:B0:14:4C:44:3B`
  (WPA2/WPA3-Mixed, Kanal 6, vermutlich fritzi-oben) scheiterte die Anmeldung reproduzierbar mit
  AUTH_FAIL (202) → Task-WDT-Reboot ca. alle 10 s, selbst bei −48 dBm (Test am USB-Hub, Strom
  daher nicht ganz ausgeschlossen). Am WPA2-only-Repeater fritzi-unten (`7C:FF:4D:FF:E2:4A`,
  Kanal 1) verbindet das Gateway stabil mit −40 bis −44 dBm. Vermutung (nicht bewiesen): Im
  Mixed-Modus wählt der ESP32 WPA3-SAE, dessen Handshake rechenintensiv ist und durch das
  sekündliche `WiFi.begin()` der MySensors-Bibliothek abgebrochen wird. Andere ESP32-Geräte im
  Netz (z. B. Shelly) sind davon nicht zwangsläufig betroffen. **Empfehlung:** Gateway per
  BSSID-Lock an einen WPA2-only-AP binden; andere APs können WPA2/WPA3 behalten.
- **Reset-Reason-Tabelle korrigiert (2.4.1):** `reset_reasons_esp32[]` enthielt
  ROM-`rtc_get_reset_reason()`-Texte, wurde aber mit `esp_reset_reason()` indiziert → falsche
  Klartexte (Code 6 als „SLC module“ statt Task-WDT). Tabelle auf `esp_reset_reason_t` umgestellt.
- **Software-Watchdog erweitert (2.4.1):** `checkTaskHealthWatchdog()` rebootet nun auch bei
  einem Stall des System-Tasks (Core 0), nicht mehr nur des MySensors-Tasks (Core 1).
- **Core-Dump-Build-Fix (2.4.1):** `summary.ex_info.exc_pc` existiert nicht; korrekt ist
  `summary.exc_pc` (war ein harter Compile-Fehler, der die Crash-Monitoring-Funktion am Bauen hinderte).

## 15. Crash-Analyse-Workflow

Nach einem erkannten Absturz (Pushover-Benachrichtigung oder manuelle Prüfung von `~/.gw_monitor/`):

1. `~/.gw_monitor/crash_<timestamp>/summary.txt` — Zeitpunkt, boot_count-Sprung, Heap-Stand
2. `bootlog.txt` — Reset-Grund der letzten Boots
3. `last_state.json` — Systemzustand bis zu 5 Minuten vor dem Absturz (Heap, Stack-Wasserzeichen, RSSI)
4. `coredump_info.txt` — Crashed Task, Exception-Ursache, PC, Backtrace-Adressen
5. `backtrace_decoded.txt` — dekodierter Backtrace mit Quelldatei und Zeilennummern

Manuelle Backtrace-Dekodierung:
```bash
~/.platformio/packages/toolchain-xtensa-esp32/bin/xtensa-esp32-elf-addr2line \
  -e .pio/build/esp32_devkitc_serial_release/firmware.elf \
  -afip 0x400d1234 0x400d5678 ...
```

## 16. Empfohlene nächste Schritte

1. `credentials.h`-Pfad vereinheitlichen (z. B. über Build-Flags/Include-Pfad), um Portabilität zu erhöhen.
2. Optional: Web-UI und Asset-Quellen (`data/static` vs. PROGMEM-Headers) mit einem klaren Build-Generierungsprozess dokumentieren.
3. Optional: Kleine Tests/Checks für ARC-Reporting, Bootlog-Rotation und Heap-Alarm ergänzen.
4. ~~BSSID-Lock auf den Erstverbindungsaufbau ausweiten~~ — **umgesetzt** (gesteuerter
   Reconnect nach dem MySensors-Connect, `MY_WIFI_BSSID`-Hook, `/reconnect` über
   `beginWifiConnect()`; siehe §7 und §14.1).
5. **Offen:** Das sekündliche `WiFi.begin()` der MySensors-Bibliothek als konkurrierenden
   Reconnect-Pfad ganz abschalten (z. B. indem die Bibliothek eine leere SSID erhält und nur noch
   `loop_Wifi()` verbindet). Würde die Vermutung zum WPA3-AUTH_FAIL testbar machen (§14.1).

