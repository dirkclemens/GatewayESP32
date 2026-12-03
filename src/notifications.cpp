#include "notifications.h"
#include "common.h"      // dbgprintf / dbgprintln / ico_*
#include <WiFi.h>
#if defined(PUSHOVER) || defined(NTFY)
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#endif

#ifdef PUSHOVER
// Pushover credentials live outside the repo tree (credentials.h, included by the
// main sketch). Declared extern here so this module stays project-portable.
extern const char *_token;
extern const char *_user;

void pushover(const char *message, const char *title)
{
	WiFiClientSecure client;
	HTTPClient http;
	client.setInsecure();
	if (!client.connect("api.pushover.net", 443)) {
		dbgprintln(ico_error, "Pushover: connect to api.pushover.net:443 failed");
		return;
	}

	const int _priority = 0;
	char pushmessage[256] = {'\0'};
	if (snprintf(pushmessage, sizeof(pushmessage),
				 "token=%s&user=%s&title=%s&message=%s&priority=%d",
				 _token, _user, title, message, _priority) < 0) {
		pushmessage[0] = '\0';
		return;
	}
	http.begin(client, "https://api.pushover.net/1/messages.json");
	const int httpCode = http.POST((uint8_t *)pushmessage, strlen(pushmessage));
	dbgprintf(httpCode == 200 ? ico_ok : ico_error, "Pushover: posting result: %d", httpCode);
	http.end();
}
#endif // PUSHOVER

#ifdef NTFY
// ntfy publish: HTTP(S) POST to https://NTFY_HOST/NTFY_TOPIC, request body = message,
// metadata via headers (Title / Priority / Tags). Optional bearer auth.
void ntfyNotify(const char *message, const char *title, const char *priority)
{
	if (WiFi.status() != WL_CONNECTED) {
		return;
	}
	WiFiClientSecure client;
	client.setInsecure();
	HTTPClient http;
	char url[160];
	snprintf(url, sizeof(url), "https://%s/%s", NTFY_HOST, NTFY_TOPIC);
	if (!http.begin(client, url)) {
		dbgprintln(ico_error, "ntfy: http.begin() failed");
		return;
	}
	http.addHeader("Title", title);
	http.addHeader("Priority", priority);
	http.addHeader("Tags", "warning");
#ifdef NTFY_AUTH_TOKEN
	http.addHeader("Authorization", "Bearer " NTFY_AUTH_TOKEN);
#endif
	const int httpCode = http.POST((uint8_t *)message, strlen(message));
	dbgprintf(httpCode == 200 ? ico_ok : ico_error, "ntfy: posting result: %d", httpCode);
	http.end();
}
#endif // NTFY

void notify(const char *message, const char *title)
{
#if defined(NTFY)
	ntfyNotify(message, title, "high");
#elif defined(PUSHOVER)
	pushover(message, title);
#else
	(void)message;
	(void)title;
#endif
}
