#pragma once
// Node-Diagnose: Signal Report (I_SIGNAL_REPORT_REQUEST, 29 -> Antwort 31) und
// I_DEBUG (28 -> Antwort 28). Die Nodes brauchen dafür MY_SIGNAL_REPORT_ENABLED bzw.
// MY_SPECIAL_DEBUG.
//
// Die Antworten tragen keinen Hinweis, welche Größe sie enthalten. Deshalb merkt sich
// das Gateway pro Node die zuletzt angefragte Größe ("pending") und ordnet die
// nächste Antwort ihr zu. Nur Antworten auf eigene Anfragen werden gespeichert.
//
// Erlaubte Codes:
//   Typ 29: "R!" Funkstrecke (Testnachricht an den Parent, Ersatz-RSSI aus den
//                Wiederholungen: -29 dBm = 0, -104 dBm = 15 Wiederholungen)
//           "U"  Verbindungsqualität zum Parent (Mittelwert, dBm)
//           "T"  Sendeleistung in dBm,  "P" Sendeleistung in %
//   Typ 28: "V"  Prozessorspannung (mV), "M" freier RAM (Byte),
//           "F"  Taktfrequenz (1/10 MHz), "R" Routing-Tabelle (nur Repeater)
//   Bewusst NICHT: I_DEBUG "E" (löscht das EEPROM des Nodes und startet ihn neu).
//
// Thread-sicher: receive() läuft auf Core 1, der Webserver auf Core 0.

#include <Arduino.h>

bool nodeDiagIsAllowedCode(uint8_t internalType, const char *code);
void nodeDiagSetPending(uint8_t nodeId, uint8_t internalType, const char *code);
// internalType: 31 (I_SIGNAL_REPORT_RESPONSE) oder 28 (I_DEBUG)
void nodeDiagRecordValue(uint8_t nodeId, uint8_t internalType, int32_t value, const char *timestamp);
void nodeDiagRecordRoute(uint8_t nodeId, uint8_t destination, uint8_t via, const char *timestamp);
// {"5":{"values":{"R!":{"v":-45,"t":"07:50:12"}},"pending":["V"],"routes":[[3,3]],"routesTime":"..."}}
void nodeDiagWriteJson(Print &out);
