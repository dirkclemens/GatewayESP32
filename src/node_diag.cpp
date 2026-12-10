#include "node_diag.h"
#include "WebServer.h"   // sendInternalNodeCommand()
#include "common.h"

#include <freertos/FreeRTOS.h>
#include <cstring>

namespace {

constexpr uint8_t DIAG_SLOTS = 32;              // Nodes mit Diagnosedaten
constexpr uint8_t DIAG_MAX_ROUTES = 32;         // Routing-Einträge pro Repeater
constexpr uint8_t DIAG_SEND_ATTEMPTS = 3;       // je Anfrage (jeweils mit nRF-Wiederholungen)
constexpr uint32_t DIAG_RETRY_GAP_MS = 150;     // Pause zwischen Sendeversuchen
constexpr uint32_t DIAG_RESPONSE_TIMEOUT_MS = 2500;
constexpr uint32_t DIAG_GAP_MS = 60;            // Pause zwischen zwei Anfragen
constexpr uint32_t DIAG_ROUTE_FIRST_MS = 3000;  // Routing: Wartezeit auf den ersten Eintrag
constexpr uint32_t DIAG_ROUTE_QUIET_MS = 1500;  // Routing: fertig nach dieser Ruhezeit

constexpr uint8_t TYPE_CHILDREN = 10;   // I_CHILDREN (nicht 14 = I_GATEWAY_READY)
constexpr uint8_t TYPE_DEBUG = 28;
constexpr uint8_t TYPE_SIGNAL_REQUEST = 29;
constexpr uint8_t TYPE_SIGNAL_RESPONSE = 31;

constexpr uint8_t DIAG_CODES = 9;
constexpr uint8_t ROUTES = 7;                   // Index des Codes "R"
constexpr uint8_t CLEAR = 8;                    // Index des Codes "C" (I_CHILDREN)
constexpr uint8_t FIRST_DEBUG = 4;
constexpr int8_t NONE = -1;
const char *const kCodes[DIAG_CODES] = {"R!", "U", "T", "P", "V", "M", "F", "R", "C"};

enum : uint8_t { ST_NONE = 0, ST_OK = 1, ST_SEND_FAILED = 2, ST_TIMEOUT = 3 };

struct DiagValue {
	uint8_t state;
	int32_t value;
	char time[9];
};

struct DiagSlot {
	bool used;
	uint8_t node;
	uint32_t lastUse;
	uint16_t queued;         // Bitmaske noch zu sendender Codes
	int8_t active;           // Code der laufenden Anfrage oder NONE
	bool sent;               // laufende Anfrage ist gesendet, Antwort steht aus
	uint8_t attempts;
	uint32_t nextAttemptMs;
	uint32_t sentMs;
	uint32_t lastRouteMs;
	DiagValue values[ROUTES];
	uint8_t routesState;
	char routesTime[9];
	uint8_t routeCount;
	uint8_t routes[DIAG_MAX_ROUTES][2];
	uint8_t clearState;      // Routing-Tabelle leeren: Ergebnis wie routesState
	char clearTime[9];
};

DiagSlot slots[DIAG_SLOTS];
uint32_t useCounter = 0;
int8_t activeSlot = NONE;     // höchstens eine Anfrage gleichzeitig im Funk
uint8_t nextSlotScan = 0;     // reihum, damit kein Node die Warteschlange blockiert
uint32_t idleUntilMs = 0;
portMUX_TYPE diagMux = portMUX_INITIALIZER_UNLOCKED;

uint8_t typeOf(uint8_t code)
{
	if (code == CLEAR) {
		return TYPE_CHILDREN;
	}
	return (code < FIRST_DEBUG) ? TYPE_SIGNAL_REQUEST : TYPE_DEBUG;
}

bool timeReached(uint32_t now, uint32_t at)
{
	return static_cast<int32_t>(now - at) >= 0;
}

void nowTime(char *dst)
{
	char buf[16] = {'\0'};
	getCurrentTimeString(buf, sizeof(buf), "%H:%M:%S");
	strncpy(dst, buf, 8);
	dst[8] = '\0';
}

void copyTime(char *dst, const char *src)
{
	strncpy(dst, src ? src : "", 8);
	dst[8] = '\0';
}

// Nur innerhalb von diagMux. Ergebnis eines Codes eintragen (Zeit ggf. später).
void setState(DiagSlot &s, uint8_t code, uint8_t state, const char *time)
{
	if (code == ROUTES) {
		s.routesState = state;
		copyTime(s.routesTime, time);
	} else if (code == CLEAR) {
		s.clearState = state;
		copyTime(s.clearTime, time);
	} else {
		s.values[code].state = state;
		copyTime(s.values[code].time, time);
	}
}

bool isBusy(const DiagSlot &s)
{
	return s.queued != 0 || s.active != NONE;
}

// Nur innerhalb von diagMux.
DiagSlot *findSlot(uint8_t node)
{
	for (uint8_t i = 0; i < DIAG_SLOTS; i++) {
		if (slots[i].used && slots[i].node == node) {
			return &slots[i];
		}
	}
	return nullptr;
}

// Nur innerhalb von diagMux. Ersetzt den am längsten unbenutzten Slot ohne laufende Abfrage.
DiagSlot *findOrCreateSlot(uint8_t node)
{
	DiagSlot *slot = findSlot(node);
	if (slot) {
		return slot;
	}
	slot = nullptr;
	for (uint8_t i = 0; i < DIAG_SLOTS; i++) {
		if (!slots[i].used) {
			slot = &slots[i];
			break;
		}
		if (!isBusy(slots[i]) && (!slot || slots[i].lastUse < slot->lastUse)) {
			slot = &slots[i];
		}
	}
	if (!slot) {
		return nullptr;
	}
	memset(slot, 0, sizeof(*slot));
	slot->used = true;
	slot->node = node;
	slot->active = NONE;
	return slot;
}

// Nur innerhalb von diagMux.
void finishActive(DiagSlot &s, uint32_t now)
{
	s.active = NONE;
	s.sent = false;
	activeSlot = NONE;
	idleUntilMs = now + DIAG_GAP_MS;
}

// Nur innerhalb von diagMux. Node nicht erreichbar: laufende und alle wartenden Codes.
void markUnreachable(DiagSlot &s, const char *time)
{
	uint16_t mask = s.queued;
	if (s.active != NONE) {
		mask |= static_cast<uint16_t>(1U << s.active);
	}
	for (uint8_t c = 0; c < DIAG_CODES; c++) {
		if (mask & (1U << c)) {
			setState(s, c, ST_SEND_FAILED, time);
		}
	}
	s.queued = 0;
}

} // namespace

uint16_t nodeDiagCodeMask(uint8_t internalType, const char *code)
{
	if (!code) {
		return 0;
	}
	for (uint8_t c = 0; c < DIAG_CODES; c++) {
		if (strcmp(kCodes[c], code) == 0 && typeOf(c) == internalType) {
			return static_cast<uint16_t>(1U << c);
		}
	}
	return 0;
}

uint16_t nodeDiagGroupMask(const char *group)
{
	if (!group) return 0;
	if (strcmp(group, "all") == 0) return DIAG_MASK_ALL;
	if (strcmp(group, "signal") == 0) return DIAG_MASK_SIGNAL;
	if (strcmp(group, "debug") == 0) return DIAG_MASK_DEBUG;
	if (strcmp(group, "routes") == 0) return DIAG_MASK_ROUTES;
	if (strcmp(group, "clear-routes") == 0) return DIAG_MASK_CLEAR;   // liest danach neu
	return 0;
}

bool nodeDiagEnqueue(uint8_t nodeId, uint16_t mask)
{
	if (mask == 0) {
		return false;
	}
	portENTER_CRITICAL(&diagMux);
	DiagSlot *slot = findOrCreateSlot(nodeId);
	if (slot) {
		slot->lastUse = ++useCounter;
		slot->queued |= mask;
	}
	portEXIT_CRITICAL(&diagMux);
	return slot != nullptr;
}

void nodeDiagRecordValue(uint8_t nodeId, uint8_t internalType, int32_t value, const char *timestamp)
{
	portENTER_CRITICAL(&diagMux);
	if (activeSlot != NONE) {
		DiagSlot &s = slots[activeSlot];
		const int8_t c = s.active;
		const bool matches = s.node == nodeId && s.sent && c != NONE && c != ROUTES &&
							 ((internalType == TYPE_SIGNAL_RESPONSE && typeOf(c) == TYPE_SIGNAL_REQUEST) ||
							  (internalType == TYPE_DEBUG && typeOf(c) == TYPE_DEBUG));
		if (matches) {
			s.values[c].state = ST_OK;
			s.values[c].value = value;
			copyTime(s.values[c].time, timestamp);
			finishActive(s, millis());
		}
	}
	portEXIT_CRITICAL(&diagMux);
}

void nodeDiagRecordRoute(uint8_t nodeId, uint8_t destination, uint8_t via, const char *timestamp)
{
	portENTER_CRITICAL(&diagMux);
	if (activeSlot != NONE) {
		DiagSlot &s = slots[activeSlot];
		if (s.node == nodeId && s.active == ROUTES && s.sent) {
			bool known = false;
			for (uint8_t i = 0; i < s.routeCount; i++) {
				if (s.routes[i][0] == destination) {
					s.routes[i][1] = via;
					known = true;
					break;
				}
			}
			if (!known && s.routeCount < DIAG_MAX_ROUTES) {
				s.routes[s.routeCount][0] = destination;
				s.routes[s.routeCount][1] = via;
				s.routeCount++;
			}
			copyTime(s.routesTime, timestamp);
			s.lastRouteMs = millis();
		}
	}
	portEXIT_CRITICAL(&diagMux);
}

void nodeDiagRecordClear(uint8_t nodeId, const char *timestamp)
{
	portENTER_CRITICAL(&diagMux);
	if (activeSlot != NONE) {
		DiagSlot &s = slots[activeSlot];
		if (s.node == nodeId && s.active == CLEAR && s.sent) {
			s.clearState = ST_OK;
			copyTime(s.clearTime, timestamp);
			// alte Einträge verwerfen und die (jetzt leere) Tabelle neu lesen
			s.routeCount = 0;
			s.routesState = ST_NONE;
			s.routesTime[0] = '\0';
			s.queued |= DIAG_MASK_ROUTES;
			finishActive(s, millis());
		}
	}
	portEXIT_CRITICAL(&diagMux);
}

void nodeDiagLoop()
{
	const uint32_t now = millis();
	bool doSend = false;
	uint8_t node = 0;
	uint8_t code = 0;
	int8_t timedOutSlot = NONE;   // Uhrzeit erst nach der Sperre eintragen
	uint8_t timedOutCode = 0;

	portENTER_CRITICAL(&diagMux);
	if (activeSlot != NONE) {
		DiagSlot &s = slots[activeSlot];
		if (!s.sent) {
			if (timeReached(now, s.nextAttemptMs)) {
				doSend = true;
				node = s.node;
				code = static_cast<uint8_t>(s.active);
			}
		} else if (s.active == ROUTES) {
			if (timeReached(now, s.lastRouteMs + DIAG_ROUTE_QUIET_MS)) {
				s.routesState = ST_OK;
				finishActive(s, now);
			}
		} else if (timeReached(now, s.sentMs + DIAG_RESPONSE_TIMEOUT_MS)) {
			setState(s, static_cast<uint8_t>(s.active), ST_TIMEOUT, "");
			timedOutSlot = activeSlot;
			timedOutCode = static_cast<uint8_t>(s.active);
			finishActive(s, now);
		}
	} else if (timeReached(now, idleUntilMs)) {
		for (uint8_t n = 0; n < DIAG_SLOTS; n++) {
			const uint8_t i = static_cast<uint8_t>((nextSlotScan + n) % DIAG_SLOTS);
			DiagSlot &s = slots[i];
			if (!s.used || s.queued == 0) {
				continue;
			}
			uint8_t c = 0;
			while (!(s.queued & (1U << c))) {
				c++;
			}
			s.queued &= static_cast<uint16_t>(~(1U << c));
			s.active = static_cast<int8_t>(c);
			s.sent = false;
			s.attempts = 0;
			s.nextAttemptMs = now;
			activeSlot = static_cast<int8_t>(i);
			nextSlotScan = static_cast<uint8_t>((i + 1) % DIAG_SLOTS);
			break;
		}
	}
	portEXIT_CRITICAL(&diagMux);

	if (timedOutSlot != NONE) {
		char time[9];
		nowTime(time);   // nicht in der Sperre: Zeitfunktionen können blockieren
		portENTER_CRITICAL(&diagMux);
		DiagSlot &s = slots[timedOutSlot];
		if (timedOutCode == CLEAR) {
			copyTime(s.clearTime, time);
		} else {
			copyTime(s.values[timedOutCode].time, time);
		}
		portEXIT_CRITICAL(&diagMux);
	}

	if (!doSend) {
		return;
	}

	// Senden außerhalb der Sperre (blockiert einige ms)
	const bool ok = sendInternalNodeCommand(node, typeOf(code), kCodes[code]);
	const uint32_t after = millis();
	char time[9];
	nowTime(time);

	portENTER_CRITICAL(&diagMux);
	if (activeSlot != NONE && slots[activeSlot].node == node && slots[activeSlot].active == code) {
		DiagSlot &s = slots[activeSlot];
		if (ok) {
			s.sent = true;
			s.sentMs = after;
			if (code == ROUTES) {
				s.routeCount = 0;
				s.routesState = ST_NONE;
				s.routesTime[0] = '\0';
				s.lastRouteMs = after + DIAG_ROUTE_FIRST_MS - DIAG_ROUTE_QUIET_MS;
			}
		} else if (++s.attempts >= DIAG_SEND_ATTEMPTS) {
			markUnreachable(s, time);
			finishActive(s, after);
		} else {
			s.nextAttemptMs = after + DIAG_RETRY_GAP_MS;
		}
	}
	portEXIT_CRITICAL(&diagMux);

	if (!ok) {
		dbgprintf(ico_warning, "node diag: send %s to node %u failed", kCodes[code], node);
	}
}

void nodeDiagWriteJson(Print &out)
{
	out.print("{");
	bool firstNode = true;
	for (uint8_t i = 0; i < DIAG_SLOTS; i++) {
		// Slot unter Sperre kopieren, ausgeben ohne Sperre
		DiagSlot s;
		portENTER_CRITICAL(&diagMux);
		s = slots[i];
		portEXIT_CRITICAL(&diagMux);
		if (!s.used) {
			continue;
		}
		out.printf("%s\"%u\":{\"values\":{", firstNode ? "" : ",", s.node);
		firstNode = false;
		bool first = true;
		for (uint8_t c = 0; c < ROUTES; c++) {
			const DiagValue &v = s.values[c];
			if (v.state == ST_NONE) {
				continue;
			}
			out.printf("%s\"%s\":{\"s\":%u", first ? "" : ",", kCodes[c], v.state);
			if (v.state == ST_OK) {
				out.printf(",\"v\":%ld", static_cast<long>(v.value));
			}
			out.printf(",\"t\":\"%s\"}", v.time);
			first = false;
		}
		out.print("},\"pending\":[");
		uint16_t pending = s.queued;
		if (s.active != NONE) {
			pending |= static_cast<uint16_t>(1U << s.active);
		}
		first = true;
		for (uint8_t c = 0; c < DIAG_CODES; c++) {
			if (pending & (1U << c)) {
				out.printf("%s\"%s\"", first ? "" : ",", kCodes[c]);
				first = false;
			}
		}
		out.print("]");
		if (s.routesState != ST_NONE || s.routeCount > 0 || (pending & DIAG_MASK_ROUTES)) {
			out.printf(",\"routes\":{\"s\":%u,\"t\":\"%s\",\"list\":[", s.routesState, s.routesTime);
			for (uint8_t r = 0; r < s.routeCount; r++) {
				out.printf("%s[%u,%u]", r ? "," : "", s.routes[r][0], s.routes[r][1]);
			}
			out.print("]}");
		}
		if (s.clearState != ST_NONE || (pending & DIAG_MASK_CLEAR)) {
			out.printf(",\"clear\":{\"s\":%u,\"t\":\"%s\"}", s.clearState, s.clearTime);
		}
		out.print("}");
	}
	out.print("}");
}
