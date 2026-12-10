#include "node_diag.h"

#include <freertos/FreeRTOS.h>
#include <cstring>

namespace {

constexpr uint8_t DIAG_SLOTS = 32;        // Nodes mit Diagnosedaten (älteste werden ersetzt)
constexpr uint8_t DIAG_MAX_ROUTES = 32;   // Routing-Einträge pro Repeater
constexpr uint8_t TYPE_DEBUG = 28;        // I_DEBUG
constexpr uint8_t TYPE_SIGNAL_REQUEST = 29;
constexpr uint8_t TYPE_SIGNAL_RESPONSE = 31;
constexpr int8_t NONE = -1;
constexpr int8_t ROUTES = 100;            // pendingDebug: Routing-Tabelle angefragt

// Reihenfolge = Anzeige-Reihenfolge. 0..3 Signal Report, 4..6 I_DEBUG.
constexpr uint8_t DIAG_CODES = 7;
constexpr uint8_t FIRST_DEBUG_CODE = 4;
const char *const kCodes[DIAG_CODES] = {"R!", "U", "T", "P", "V", "M", "F"};

struct DiagValue {
	bool set;
	int32_t value;
	char time[9];
};

struct DiagSlot {
	bool used;
	uint8_t node;
	uint32_t lastUse;
	int8_t pendingSignal;
	int8_t pendingDebug;
	DiagValue values[DIAG_CODES];
	bool routesRequested;
	uint8_t routeCount;
	uint8_t routes[DIAG_MAX_ROUTES][2];
	char routesTime[9];
};

DiagSlot slots[DIAG_SLOTS];
uint32_t useCounter = 0;
portMUX_TYPE diagMux = portMUX_INITIALIZER_UNLOCKED;

int8_t codeIndex(const char *code)
{
	if (!code) {
		return NONE;
	}
	for (uint8_t i = 0; i < DIAG_CODES; i++) {
		if (strcmp(kCodes[i], code) == 0) {
			return static_cast<int8_t>(i);
		}
	}
	return NONE;
}

void copyTime(char *dst, const char *src)
{
	strncpy(dst, src ? src : "", 8);
	dst[8] = '\0';
}

// Nur innerhalb von diagMux aufrufen.
DiagSlot *findSlot(uint8_t node)
{
	for (uint8_t i = 0; i < DIAG_SLOTS; i++) {
		if (slots[i].used && slots[i].node == node) {
			return &slots[i];
		}
	}
	return nullptr;
}

// Nur innerhalb von diagMux aufrufen. Ersetzt notfalls den am längsten unbenutzten Slot.
DiagSlot *findOrCreateSlot(uint8_t node)
{
	DiagSlot *slot = findSlot(node);
	if (slot) {
		return slot;
	}
	slot = &slots[0];
	for (uint8_t i = 0; i < DIAG_SLOTS; i++) {
		if (!slots[i].used) {
			slot = &slots[i];
			break;
		}
		if (slots[i].lastUse < slot->lastUse) {
			slot = &slots[i];
		}
	}
	memset(slot, 0, sizeof(*slot));
	slot->used = true;
	slot->node = node;
	slot->pendingSignal = NONE;
	slot->pendingDebug = NONE;
	return slot;
}

} // namespace

bool nodeDiagIsAllowedCode(uint8_t internalType, const char *code)
{
	if (internalType == TYPE_DEBUG && code && strcmp(code, "R") == 0) {
		return true;
	}
	const int8_t idx = codeIndex(code);
	if (idx == NONE) {
		return false;
	}
	if (internalType == TYPE_SIGNAL_REQUEST) {
		return idx < FIRST_DEBUG_CODE;
	}
	if (internalType == TYPE_DEBUG) {
		return idx >= FIRST_DEBUG_CODE;
	}
	return false;
}

void nodeDiagSetPending(uint8_t nodeId, uint8_t internalType, const char *code)
{
	if (!nodeDiagIsAllowedCode(internalType, code)) {
		return;
	}
	portENTER_CRITICAL(&diagMux);
	DiagSlot *slot = findOrCreateSlot(nodeId);
	slot->lastUse = ++useCounter;
	if (internalType == TYPE_SIGNAL_REQUEST) {
		slot->pendingSignal = codeIndex(code);
	} else if (strcmp(code, "R") == 0) {
		slot->pendingDebug = ROUTES;
		slot->routesRequested = true;
		slot->routeCount = 0;
		slot->routesTime[0] = '\0';
	} else {
		slot->pendingDebug = codeIndex(code);
	}
	portEXIT_CRITICAL(&diagMux);
}

void nodeDiagRecordValue(uint8_t nodeId, uint8_t internalType, int32_t value, const char *timestamp)
{
	portENTER_CRITICAL(&diagMux);
	DiagSlot *slot = findSlot(nodeId);
	if (slot) {
		int8_t *pending = nullptr;
		if (internalType == TYPE_SIGNAL_RESPONSE) {
			pending = &slot->pendingSignal;
		} else if (internalType == TYPE_DEBUG && slot->pendingDebug != ROUTES) {
			pending = &slot->pendingDebug;
		}
		if (pending && *pending >= 0 && *pending < DIAG_CODES) {
			DiagValue &v = slot->values[*pending];
			v.set = true;
			v.value = value;
			copyTime(v.time, timestamp);
			*pending = NONE;
		}
	}
	portEXIT_CRITICAL(&diagMux);
}

void nodeDiagRecordRoute(uint8_t nodeId, uint8_t destination, uint8_t via, const char *timestamp)
{
	portENTER_CRITICAL(&diagMux);
	DiagSlot *slot = findSlot(nodeId);
	if (slot && slot->pendingDebug == ROUTES) {
		bool known = false;
		for (uint8_t i = 0; i < slot->routeCount; i++) {
			if (slot->routes[i][0] == destination) {
				slot->routes[i][1] = via;
				known = true;
				break;
			}
		}
		if (!known && slot->routeCount < DIAG_MAX_ROUTES) {
			slot->routes[slot->routeCount][0] = destination;
			slot->routes[slot->routeCount][1] = via;
			slot->routeCount++;
		}
		copyTime(slot->routesTime, timestamp);
	}
	portEXIT_CRITICAL(&diagMux);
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
		if (!firstNode) {
			out.print(",");
		}
		firstNode = false;
		out.printf("\"%u\":{\"values\":{", s.node);
		bool first = true;
		for (uint8_t c = 0; c < DIAG_CODES; c++) {
			if (!s.values[c].set) {
				continue;
			}
			out.printf("%s\"%s\":{\"v\":%ld,\"t\":\"%s\"}",
					   first ? "" : ",",
					   kCodes[c],
					   static_cast<long>(s.values[c].value),
					   s.values[c].time);
			first = false;
		}
		out.print("},\"pending\":[");
		first = true;
		if (s.pendingSignal >= 0 && s.pendingSignal < DIAG_CODES) {
			out.printf("\"%s\"", kCodes[s.pendingSignal]);
			first = false;
		}
		if (s.pendingDebug >= 0 && s.pendingDebug < DIAG_CODES) {
			out.printf("%s\"%s\"", first ? "" : ",", kCodes[s.pendingDebug]);
		}
		out.print("]");
		if (s.routesRequested) {
			out.print(",\"routes\":[");
			for (uint8_t r = 0; r < s.routeCount; r++) {
				out.printf("%s[%u,%u]", r ? "," : "", s.routes[r][0], s.routes[r][1]);
			}
			out.printf("],\"routesTime\":\"%s\"", s.routesTime);
		}
		out.print("}");
	}
	out.print("}");
}
