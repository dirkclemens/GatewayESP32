#pragma once
//=====================================================================
// Reusable push-notification helpers (Pushover / ntfy).
//
// Portable across projects: depends only on Arduino WiFi + HTTPClient and
// the backend flags in config.h. Select exactly ONE backend in config.h:
//   PUSHOVER  -> Pushover.net  (needs `extern const char *_token, *_user;`)
//   NTFY      -> ntfy over HTTPS (NTFY_HOST / NTFY_TOPIC, optional NTFY_AUTH_TOKEN)
//
// NOTE: both backends use HTTPS, so each call incurs a transient mbedTLS heap
// spike (~16-40 KB). Treat this as best-effort and do NOT rely on it when heap
// is critically low (use the MQTT alert path for that).
//=====================================================================
#include <Arduino.h>
#include "config.h"

// Backend-agnostic entry point (dispatches to the backend enabled in config.h).
void notify(const char *message, const char *title = "MySensors Gateway");

#ifdef PUSHOVER
void pushover(const char *message, const char *title = "MySensors Gateway");
#endif
#ifdef NTFY
void ntfyNotify(const char *message, const char *title, const char *priority = "default");
#endif
