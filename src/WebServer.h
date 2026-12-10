#include "config.h"

void setup_WebServer();
void loop_WebServer();
void send_Event(const char *content, const char *section);
bool isWebDebugCompiled();
bool isWebDebugEnabled();
void setWebDebugEnabled(bool enabled);
bool isWebLiveUiEnabled();
void setWebLiveUiEnabled(bool enabled);
bool isTelnetRuntimeEnabled();
void setTelnetRuntimeEnabled(bool enabled);
bool isOtaRuntimeEnabled();
void setOtaRuntimeEnabled(bool enabled);
uint32_t getOtaWindowRemainingSec();
uint32_t getUiUpdateIntervalMs();
bool setUiUpdateIntervalMs(uint32_t intervalMs);
uint32_t getBootLogMaxEntries();
bool setBootLogMaxEntries(uint32_t maxEntries);
uint32_t getWifiAuthFailBackoffMs();
bool setWifiAuthFailBackoffMs(uint32_t backoffMs);
uint32_t getWifiAuthFailBackoffThreshold();
bool setWifiAuthFailBackoffThreshold(uint32_t threshold);
int32_t getWifiTxPowerQdBm();
int32_t getWifiTxPowerActualQdBm();
bool setWifiTxPowerQdBm(int32_t qdbm);
int32_t getRf24PaLevel();          // 0=MIN 1=LOW 2=HIGH 3=MAX (requested/configured)
int32_t getRf24PaLevelActual();    // read back from the radio, -1 = not yet known
bool setRf24PaLevel(int32_t level);
bool setWifiRepeaterBssid(const String &bssid);
const char *getWifiRepeaterBssid();
bool isWifiRepeaterBssidLocked();
void requestWifiBssidSteer();   // reconnect if not on the locked BSSID (handled in loop_Wifi)
void requestWifiReconnect();    // unconditional reconnect via the lock-aware path
const char *getNodeNameById(uint8_t nodeId);
bool sendBinaryActuatorCommand(uint8_t nodeId, uint8_t sensorId, bool on);
bool sendInternalNodeCommand(uint8_t nodeId, uint8_t internalType, const char *payload = "");
void registerPresentedSensor(uint8_t nodeId, uint8_t sensorId);
bool updateSensorStateCache(uint8_t nodeId,
							uint8_t sensorId,
							const char *msgType,
							const char *payload,
							const char *timestamp,
							bool isSetMessage);
void triggerNtpSync();
void updateHealthSnapshot(uint32_t bootCount,
						  uint32_t lastBootEpoch,
						  uint8_t resetReasonCode,
						  const char *resetReasonText,
						  const char *resetReasonRaw,
						  const char *lastRestartMarker,
						  bool ntpSynced);
