#pragma once
// Node-Diagnose: Signal Report (I_SIGNAL_REPORT_REQUEST, 29 -> Antwort 31) und
// I_DEBUG (28 -> Antwort 28). Die Nodes brauchen dafür MY_SIGNAL_REPORT_ENABLED bzw.
// MY_SPECIAL_DEBUG.
//
// Ablauf: Der Webserver (Core 0) stellt Abfragen nur in eine Warteschlange.
// nodeDiagLoop() im MySensors-Loop (Core 1) sendet sie nacheinander: immer nur eine
// Anfrage gleichzeitig, bis zu DIAG_SEND_ATTEMPTS Sendeversuche, dann bis zur Antwort
// oder zum Timeout warten. Nur so lassen sich die Antworten zuordnen: Sie sagen nicht,
// welche Größe sie enthalten.
//
// Codes (Bit in der Maske):
//   Signal Report (29): 0 "R!" Funkstrecke (Testnachricht an den Parent; Ersatz-RSSI aus
//                              den Wiederholungen: -29 dBm = 0, -104 dBm = 15 Wdh.)
//                       1 "U"  Verbindungsqualität zum Parent (Mittelwert, dBm)
//                       2 "T"  Sendeleistung dBm,  3 "P" Sendeleistung %
//   I_DEBUG (28):       4 "V"  Prozessorspannung mV, 5 "M" freier RAM Byte,
//                       6 "F"  Taktfrequenz 1/10 MHz, 7 "R" Routing-Tabelle (Repeater)
//   I_CHILDREN (10):    8 "C"  Routing-Tabelle des Repeaters leeren (Antwort I_CHILDREN "OK").
//                              Nur Routing-Einträge, Node-ID und übrige Einstellungen
//                              bleiben. Nach "OK" wird die Tabelle automatisch neu gelesen.
//   Bewusst NICHT: I_DEBUG "E" (löscht das ganze EEPROM des Nodes und startet ihn neu).

#include <Arduino.h>

constexpr uint16_t DIAG_MASK_SIGNAL = 0x0F;   // R! U T P
constexpr uint16_t DIAG_MASK_DEBUG  = 0x70;   // V M F
constexpr uint16_t DIAG_MASK_ALL    = 0x7F;   // alles außer Routing-Tabelle
constexpr uint16_t DIAG_MASK_ROUTES = 0x80;   // R
constexpr uint16_t DIAG_MASK_CLEAR  = 0x100;  // C (Routing-Tabelle leeren)

// Bit für einen einzelnen Code (Typ 28/29 + Code), 0 = nicht erlaubt
uint16_t nodeDiagCodeMask(uint8_t internalType, const char *code);
// Maske für eine Gruppe: "all", "signal", "debug", "routes", "clear-routes"; 0 = unbekannt
uint16_t nodeDiagGroupMask(const char *group);
// false: kein freier Platz (zu viele Nodes mit laufender Abfrage)
bool nodeDiagEnqueue(uint8_t nodeId, uint16_t mask);

// aus receive() (Core 1); internalType 31 (I_SIGNAL_REPORT_RESPONSE) oder 28 (I_DEBUG)
void nodeDiagRecordValue(uint8_t nodeId, uint8_t internalType, int32_t value, const char *timestamp);
void nodeDiagRecordRoute(uint8_t nodeId, uint8_t destination, uint8_t via, const char *timestamp);
// aus receive() (Core 1): I_CHILDREN "OK" = Routing-Tabelle geleert
void nodeDiagRecordClear(uint8_t nodeId, const char *timestamp);

// aus dem MySensors-Loop (Core 1)
void nodeDiagLoop();

// {"24":{"values":{"R!":{"s":1,"v":-45,"t":"07:50:12"},"U":{"s":3,"t":"..."}},
//        "pending":["V","M"],
//        "routes":{"s":1,"t":"...","list":[[3,3],[103,24]]},
//        "clear":{"s":1,"t":"..."}}}
// s: 1 = Wert, 2 = nicht erreichbar (send failed), 3 = keine Antwort
void nodeDiagWriteJson(Print &out);
