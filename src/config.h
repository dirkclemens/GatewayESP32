#pragma once

/* includes */
#include <Arduino.h>
#include <pgmspace.h>               // for flash constants to save ram

// #define __SWVERSION__       "2.0.10"
#define __SWVERSION__       "2.4.1" // HA

#define OTA
#define WWW
#define WWW_PORT            80
#define WITH_WEB_DEBUG
#define TELNET
#define TELNET_PORT         23
#define NTP

// Notification backend — enable exactly ONE.
// #define PUSHOVER          // Pushover.net (needs _token/_user in credentials.h)
#define NTFY                 // ntfy over HTTPS
#ifdef NTFY
  #define NTFY_HOST  "mbx.uber.space"  // ntfy server host
  #define NTFY_TOPIC "ntfy"            // topic -> POST https://<host>/<topic>
  // #define NTFY_AUTH_TOKEN "tk_xxx"  // only if the topic requires auth; prefer credentials.h
#endif

// MQTT status/alert channel (dedicated client + Last-Will). Requires the MQTT
// gateway (WITH_MQTT in main.cpp); reuses MY_CONTROLLER_IP_ADDRESS / MY_PORT.
// Publishes: <topic>/status = online|offline (retained, LWT), <topic>/alert = text.
#define MQTT_STATUS
#ifdef MQTT_STATUS
  #define MQTT_STATUS_CLIENT_ID "GatewayESP32-status"
  #define MQTT_STATUS_TOPIC     "smarthome/GatewayESP32"
  #define MQTT_TELEMETRY_INTERVAL_MS 300000UL  // 5 min
#endif
// Optional external heartbeat target (for server-side monitoring)
#define EXTERNAL_HEARTBEAT_URL "http://192.168.2.222:18080/mysensors/heartbeat"
#define EXTERNAL_HEARTBEAT_INTERVAL_MS 60000UL

// Dual-core task health monitoring (software watchdog)
#define TASK_HEALTH_WATCHDOG_STALL_MS 15000UL
#define TASK_HEALTH_DIAG_INTERVAL_MS 30000UL

// Persistent bootlog retention (ring-like behavior via bounded history)
#define BOOTLOG_MAX_ENTRIES 200U

// WiFi reconnect behavior tuning
#define CFG_WIFI_RECONNECT_MIN_FAIL_MS 3000UL
#define CFG_WIFI_RECONNECT_BASE_INTERVAL_MS 15000UL
#define CFG_WIFI_RECONNECT_MAX_INTERVAL_MS 60000UL
#define CFG_WIFI_STACK_RECOVERY_MS (1000UL * 60UL * 5UL)
#define CFG_WIFI_RECONNECT_TIMEOUT_MS (1000UL * 60UL * 10UL)
#define CFG_WIFI_TIMEOUT_CYCLES_BEFORE_RESTART 1U
#define CFG_WIFI_AUTHFAIL_BACKOFF_MS 60000UL
#define CFG_WIFI_AUTHFAIL_STREAK_BACKOFF_THRESHOLD 5U
// With a BSSID lock set: if the locked AP is not reached within this time after a
// disconnect (AP off, out of range, wrong BSSID), allow any AP of the same SSID.
#define CFG_WIFI_BSSID_LOCK_FALLBACK_MS 45000UL

// On weak links, disabling modem sleep often reduces beacon timeout events.
#define WIFI_DISABLE_POWERSAVE 1

// WiFi TX power in quarter-dBm, i.e. the raw wifi_power_t values (78 = 19.5 dBm
// default/max, 44 = 11 dBm, 20 = 5 dBm). Lowering it cuts the peak supply current
// draw, which matters on a marginal 3V3 rail (brownout resets). On a strong link
// (RSSI better than about -60 dBm) 11 dBm still connects reliably.
// This is only the boot default; the Settings tab overrides it at runtime and
// persists the choice to SPIFFS.
#define CFG_WIFI_TX_POWER_QDBM 78

// Static IP (comment out WITH_STATIC_IP to fall back to DHCP).
// DNS1 must be a real resolver because the NTP_SERVER entries are hostnames.
#define WITH_STATIC_IP
#ifdef WITH_STATIC_IP
  #define WIFI_STATIC_IP      192, 168, 2, 188
  #define WIFI_STATIC_GATEWAY 192, 168, 2, 1
  #define WIFI_STATIC_SUBNET  255, 255, 255, 0
  #define WIFI_STATIC_DNS1    192, 168, 2, 1
  #define WIFI_STATIC_DNS2    0, 0, 0, 0
#endif

// enter your time zone (https://remotemonitoringsystems.ca/time-zone-abbreviations.php)
static const char TZ_INFO[] = "CET-1CEST-2,M3.5.0/02:00:00,M10.5.0/03:00:00";
static const char * const NTP_SERVER[] = {"fritz.box", "de.pool.ntp.org", "ptbtime1.ptb.de", "europe.pool.ntp.org"};

/** FLASH constants, to save on RAM **/
static const PROGMEM char EOL[] = "\r\n";
