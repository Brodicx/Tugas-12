#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>

// Hemat Flash (~100 KB) & RAM pada Wokwi: matikan UDP local control & mDNS
// (tidak terpakai pada jaringan NAT Wokwi; koneksi Cloud WSS/TLS tetap aktif penuh)
#define SINRICPRO_NO_LOCAL_CONTROL
#define SINRICPRO_NOMDNS
#define NODEBUG_WEBSOCKETS

#include <SinricPro.h>
#include <SinricProLight.h>
#include <SinricProSwitch.h>
#include <SinricProBlinds.h>
#include <SinricProLock.h>

// ===================== KONFIGURASI JARINGAN & MQTT =====================
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;

// Ganti ID ini agar unik dan samakan dengan input di index.html
const String DEVICE_ID = "smarthome_iot_01";

// PIN default Smart Door Lock (ganti dengan placeholder sebelum upload ke repo publik)
const String DOOR_PIN = "";

// ===================== KONFIGURASI SINRIC PRO (PLACEHOLDER) =====================
// KEAMANAN: Jangan pernah commit/push kredensial asli ke GitHub publik atau Wokwi publik.
// Kembalikan seluruh nilai ke "MASUKKAN_..." sebelum membagikan kode.
// Jika kuota akun Sinric Pro gratis terbatas, cukup isi Device ID perangkat prioritas;
// sisanya biarkan "MASUKKAN_..." (otomatis dilewati oleh isConfigured()).
const char* SINRIC_APP_KEY         = "c6f92c9f-44f8-4c00-9fc8-f90c80e70421";
const char* SINRIC_APP_SECRET      = "bc81c07d-d485-488d-bc50-3a3c56e76a96-39855e5c-f682-4047-9c45-c4f4beb18b9d";

const char* SINRIC_LIGHT_ID        = "6b3373622f2515c1296d38da";       // #1  Smart Lighting (Smart Light Bulb)
const char* SINRIC_MOTION_AUTO_ID  = "MASUKKAN_SINRIC_MOTION_AUTO_ID"; // #2  Motion-Based Lighting (Switch)
const char* SINRIC_ENERGY_RST_ID   = "MASUKKAN_SINRIC_ENERGY_RST_ID";  // #3  Reset Energi kWh (Switch)
const char* SINRIC_LOCK_ID         = "6b3380e272aaa20aa8516f07";        // #4  Smart Door Lock (Smart Lock)
const char* SINRIC_SECURITY_ID     = "MASUKKAN_SINRIC_SECURITY_ID";    // #5  Intruder Detection (Switch)
const char* SINRIC_AC_ID           = "MASUKKAN_SINRIC_AC_ID";          // #8  Temperature Control AC (Switch)
const char* SINRIC_CURTAIN_ID      = "6b33809272aaa20aa8516e26";     // #9  Smart Curtain (Blinds)
const char* SINRIC_FAN_ID          = "MASUKKAN_SINRIC_FAN_ID";         // #10 Smart Ventilation Fan (Switch)
const char* SINRIC_TANK_PUMP_ID    = "MASUKKAN_SINRIC_TANK_PUMP_ID";   // #11 Water Tank Pump (Switch)
const char* SINRIC_SOIL_PUMP_ID    = "MASUKKAN_SINRIC_SOIL_PUMP_ID";   // #12 Plant Watering Pump (Switch)
const char* SINRIC_TRASH_ID        = "MASUKKAN_SINRIC_TRASH_ID";       // #13 Smart Trash Bin (Switch)
const char* SINRIC_AUTO_MODE_ID    = "MASUKKAN_SINRIC_AUTO_MODE_ID";   // #15 Scene Mode Otomatis (Switch)
const char* SINRIC_AWAY_MODE_ID    = "MASUKKAN_SINRIC_AWAY_MODE_ID";   // #15 Scene Mode Pergi (Switch)
const char* SINRIC_SCHED_ID        = "MASUKKAN_SINRIC_SCHED_ID";       // #16 Automation Scheduling (Switch)

// ===================== PEMETAAN PIN GPIO ESP32 =====================
const int PIN_LIGHT         = 2;   // #1 Smart Lighting
const int PIN_PIR           = 32;  // #2 & #5 PIR Motion
const int PIN_MOTION_LED    = 12;  // #2 Corridor Light
const int PIN_ENERGY_ADC    = 34;  // #3 Potentiometer arus beban (ADC1)
const int PIN_SERVO_DOOR    = 25;  // #4 Servo Door Lock
const int PIN_BUZZER        = 23;  // #5 & #7 Alarm Buzzer
const int PIN_DOOR_SW       = 14;  // #6 Reed switch pintu
const int PIN_WINDOW_SW     = 15;  // #6 Reed switch jendela
const int PIN_GAS_ADC       = 39;  // #7 Gas Sensor MQ-2 AOUT (VN / ADC1)
const int PIN_DHT           = 4;   // #8 DHT22
const int PIN_AC_LED        = 16;  // #8 AC Cooler (RX2)
const int PIN_LDR_ADC       = 36;  // #9 LDR AO (VP / ADC1)
const int PIN_SERVO_CURTAIN = 26;  // #9 Servo Curtain
const int PIN_FAN_LED       = 17;  // #10 Exhaust Fan (TX2)
const int PIN_TANK_TRIG     = 5;   // #11 Ultrasonic TRIG
const int PIN_TANK_ECHO     = 18;  // #11 Ultrasonic ECHO
const int PIN_TANK_PUMP     = 19;  // #11 Tank Water Pump
const int PIN_SOIL_ADC      = 35;  // #12 Soil Moisture Pot (ADC1)
const int PIN_SOIL_PUMP     = 33;  // #12 Plant Watering Pump
const int PIN_TRASH_BTN     = 13;  // #13 Trash Proximity Button (IR sim)
const int PIN_SERVO_TRASH   = 27;  // #13 Servo Trash Lid

// ===================== OBJEK PERANGKAT =====================
WiFiClient espClient;
PubSubClient client(espClient);
LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(PIN_DHT, DHT22);
Servo srvDoor, srvCurtain, srvTrash;

// ===================== VARIABEL STATE (DEFAULT MATI SEMUA) =====================
// #1 Lighting
bool lightOn = false;

// #2 Motion Lighting
bool motionAuto = false;
bool pirDetected = false;
bool motionLightOn = false;
unsigned long lastMotionMs = 0;

// #3 Energy Monitoring
float currentA = 0.0;
float powerW = 0.0;
float energyKwh = 0.0;
unsigned long lastEnergyMs = 0;

// #4 Door Lock (posisi istirahat aman: terkunci di 0 derajat)
bool doorLocked = true;

// #5 Intruder Detection
bool securityArmed = false;
bool intruderAlarm = false;

// #6 Door & Window
bool doorOpen = false;
bool windowOpen = false;

// #7 Smoke & Gas (Hysteresis >70% ON, <35% OFF saat Auto Alarm aktif)
int gasPct = 0;
bool gasAlarmAuto = false;
bool gasAlarm = false;

// #8 Temperature Control (Hysteresis >28C ON, <25.5C OFF saat Auto aktif)
float tempC = 26.0;
float humPct = 60.0;
bool acAuto = false;
bool acOn = false;

// #9 Smart Curtain (Hysteresis >65% buka, <35% tutup saat Auto aktif)
int lightPct = 50;
bool curtainAuto = false;
bool curtainOpen = false;

// #10 Ventilation
bool fanAuto = false;
bool fanOn = false;

// #11 Water Tank (Hysteresis <25% ON, >=90% OFF saat Auto aktif)
int tankPct = 50;
bool tankAuto = false;
bool tankPumpOn = false;

// #12 Plant Watering (Hysteresis <35% ON, >=70% OFF saat Auto aktif)
int soilPct = 50;
bool soilAuto = false;
bool soilPumpOn = false;

// #13 Smart Trash Bin
bool trashOpen = false;
unsigned long trashOpenMs = 0;
bool lastTrashBtn = HIGH;

// #16 Scheduling (WIB / UTC+7)
bool schedEnabled = false;
String schedLightOn = "18:00";
String schedLightOff = "05:30";
String schedCurtainOpen = "06:00";
String schedCurtainClose = "18:00";
String schedWaterOn = "07:00";
String schedWaterOff = "07:02";
String currentTimeStr = "--:--";
int lastSchedMinuteKey = -1;

// ===================== STATE SINKRONISASI SINRIC PRO =====================
bool sinricEnabled = false;
bool sinricConnected = false;
bool sinricInitialSynced = false;

// Shadow state untuk mendeteksi perubahan lokal -> cloud tanpa flood
bool prevSinricLight      = false;
bool prevSinricMotionAuto = false;
bool prevSinricEnergyRst  = false;
bool prevSinricLock       = true;
bool prevSinricSecurity   = false;
bool prevSinricAc         = false;
bool prevSinricCurtain    = false;
bool prevSinricFan        = false;
bool prevSinricTankPump   = false;
bool prevSinricSoilPump   = false;
bool prevSinricTrash      = false;
bool prevSinricAutoMode   = false;
bool prevSinricAwayMode   = false;
bool prevSinricSched      = false;

// Aksi momentary reset energi & pemulihan status kunci setelah penolakan buka via suara
bool energyResetPulseActive = false;
unsigned long energyResetPulseMs = 0;
bool forceLockResync = false;
unsigned long forceLockResyncMs = 0;

// Timer Non-Blocking
unsigned long lastSensorMs = 0;
unsigned long lastDhtMs = 0;
unsigned long lastLcdMs = 0;
unsigned long lastTeleMs = 0;
unsigned long lastMqttAttemptMs = 0;
unsigned long lastWifiAttemptMs = 0;
unsigned long lastSinricSyncMs = 0;
int lcdPage = 0;
bool forceTele = false;

const unsigned long MQTT_RETRY_INTERVAL_MS  = 5000UL;
const unsigned long WIFI_RETRY_INTERVAL_MS  = 10000UL;
const unsigned long SINRIC_SYNC_INTERVAL_MS = 400UL; // Maks 1 event sinkronisasi per 400 ms (anti-flood)

// ===================== FUNGSI BANTU =====================
bool isConfigured(const char* val) {
  if (val == nullptr || val[0] == '\0') return false;
  if (strncmp(val, "MASUKKAN_", 9) == 0 || strncmp(val, "YOUR_", 5) == 0) return false;
  return strlen(val) >= 8;
}

bool isAllAutoActive() {
  return motionAuto && gasAlarmAuto && acAuto && curtainAuto && fanAuto && tankAuto && soilAuto;
}

bool isAwayModeActive() {
  return securityArmed && doorLocked && !lightOn && !acOn && !curtainOpen && !fanOn;
}

String extractJsonStr(const String& json, const String& key, const String& fallback) {
  String pattern = "\"" + key + "\":\"";
  int start = json.indexOf(pattern);
  if (start < 0) return fallback;
  start += pattern.length();
  int end = json.indexOf('"', start);
  if (end < 0) return fallback;
  return json.substring(start, end);
}

int readUltrasonicTankPct() {
  digitalWrite(PIN_TANK_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TANK_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TANK_TRIG, LOW);

  unsigned long dur = pulseIn(PIN_TANK_ECHO, HIGH, 30000UL);
  if (dur == 0) return tankPct;

  float distCm = dur * 0.0343 / 2.0;
  int pct = map((int)distCm, 100, 10, 0, 100);
  return constrain(pct, 0, 100);
}

void applyOutputs() {
  digitalWrite(PIN_LIGHT, lightOn ? HIGH : LOW);
  digitalWrite(PIN_MOTION_LED, motionLightOn ? HIGH : LOW);
  digitalWrite(PIN_AC_LED, acOn ? HIGH : LOW);
  digitalWrite(PIN_FAN_LED, fanOn ? HIGH : LOW);
  digitalWrite(PIN_TANK_PUMP, tankPumpOn ? HIGH : LOW);
  digitalWrite(PIN_SOIL_PUMP, soilPumpOn ? HIGH : LOW);

  srvDoor.write(doorLocked ? 0 : 90);
  srvCurtain.write(curtainOpen ? 90 : 0);
  srvTrash.write(trashOpen ? 90 : 0);

  if (gasAlarm || intruderAlarm) {
    tone(PIN_BUZZER, gasAlarm ? 1600 : 1000);
  } else {
    noTone(PIN_BUZZER);
  }
}

void setAllOff() {
  lightOn = false;
  motionAuto = false;
  motionLightOn = false;
  securityArmed = false;
  intruderAlarm = false;
  gasAlarmAuto = false;
  gasAlarm = false;
  acAuto = false;
  acOn = false;
  curtainAuto = false;
  curtainOpen = false;
  fanAuto = false;
  fanOn = false;
  tankAuto = false;
  tankPumpOn = false;
  soilAuto = false;
  soilPumpOn = false;
  trashOpen = false;
  schedEnabled = false;
  doorLocked = true;
  applyOutputs();
  forceTele = true;
}

void publishEvent(const String& msg) {
  if (!client.connected()) return;
  String evTopic = "praktikum/" + DEVICE_ID + "/event";
  client.publish(evTopic.c_str(), msg.c_str());
}

void snapshotSinricShadowStates() {
  prevSinricLight      = lightOn;
  prevSinricMotionAuto = motionAuto;
  prevSinricEnergyRst  = energyResetPulseActive;
  prevSinricLock       = doorLocked;
  prevSinricSecurity   = securityArmed;
  prevSinricAc         = acOn;
  prevSinricCurtain    = curtainOpen;
  prevSinricFan        = fanOn;
  prevSinricTankPump   = tankPumpOn;
  prevSinricSoilPump   = soilPumpOn;
  prevSinricTrash      = trashOpen;
  prevSinricAutoMode   = isAllAutoActive();
  prevSinricAwayMode   = isAwayModeActive();
  prevSinricSched      = schedEnabled;
}

// ===================== CALLBACK SINRIC PRO (GOOGLE HOME / GEMINI) =====================
// #1 Smart Lighting (Smart Light Bulb)
bool onSinricLightPower(const String& deviceId, bool& state) {
  lightOn = state;
  prevSinricLight = lightOn;
  applyOutputs();
  forceTele = true;
  Serial.printf("[SinricPro] Lampu -> %s\r\n", state ? "ON" : "OFF");
  publishEvent(String("SinricPro: Lampu utama ") + (state ? "DINYALAKAN." : "DIMATIKAN."));
  return true;
}

// #4 Smart Door Lock (Security-by-Design: Kunci OK, Buka via suara DITOLAK wajib PIN)
bool onSinricLockState(const String& deviceId, bool& lockState) {
  if (lockState) {
    doorLocked = true;
    prevSinricLock = true;
    forceLockResync = false;
    applyOutputs();
    forceTele = true;
    Serial.println("[SinricPro] Pintu DIKUNCI (0 deg).");
    publishEvent("SinricPro: Pintu DIKUNCI melalui Google Home.");
    return true;
  }

  lockState = doorLocked;
  forceLockResync = true;
  forceLockResyncMs = millis();
  Serial.println("[SinricPro] KEAMANAN: Buka pintu via suara DITOLAK! Wajib PIN di dashboard.");
  publishEvent("Keamanan (SinricPro): Buka pintu via suara DITOLAK! Gunakan PIN di dashboard.");
  return false;
}

// #9 Smart Curtain (Blinds: onPowerState, onRangeValue, onAdjustRangeValue)
bool onSinricCurtainPower(const String& deviceId, bool& state) {
  curtainAuto = false;
  curtainOpen = state;
  prevSinricCurtain = curtainOpen;
  applyOutputs();
  forceTele = true;
  Serial.printf("[SinricPro] Tirai -> %s\r\n", state ? "BUKA" : "TUTUP");
  publishEvent(String("SinricPro: Tirai ") + (state ? "DIBUKA." : "DITUTUP."));
  return true;
}

bool onSinricCurtainRange(const String& deviceId, int& rangeValue) {
  curtainAuto = false;
  curtainOpen = (rangeValue > 0);
  rangeValue = curtainOpen ? 100 : 0;
  prevSinricCurtain = curtainOpen;
  applyOutputs();
  forceTele = true;
  Serial.printf("[SinricPro] Tirai (%d%%) -> %s\r\n", rangeValue, curtainOpen ? "BUKA" : "TUTUP");
  publishEvent(String("SinricPro: Tirai ") + (curtainOpen ? "DIBUKA." : "DITUTUP."));
  return true;
}

bool onSinricCurtainAdjustRange(const String& deviceId, int& rangeValueDelta) {
  int newPos = constrain((curtainOpen ? 100 : 0) + rangeValueDelta, 0, 100);
  curtainAuto = false;
  curtainOpen = (newPos > 0);
  rangeValueDelta = curtainOpen ? 100 : 0;
  prevSinricCurtain = curtainOpen;
  applyOutputs();
  forceTele = true;
  publishEvent(String("SinricPro: Tirai ") + (curtainOpen ? "DIBUKA." : "DITUTUP."));
  return true;
}

// Dispatcher terpadu untuk seluruh perangkat bertipe Switch (hemat Flash & RAM)
bool onSinricSwitchPower(const String& deviceId, bool& state) {
  if (deviceId == SINRIC_MOTION_AUTO_ID) {
    motionAuto = state;
    if (!motionAuto) motionLightOn = false;
    prevSinricMotionAuto = motionAuto;
    publishEvent(String("SinricPro: Lampu gerak PIR ") + (state ? "AKTIF." : "NONAKTIF."));
  } else if (deviceId == SINRIC_ENERGY_RST_ID) {
    if (state) {
      energyKwh = 0.0;
      energyResetPulseActive = true;
      energyResetPulseMs = millis();
      prevSinricEnergyRst = true;
      publishEvent("SinricPro: Meter energi (kWh) direset ke 0.000.");
    } else {
      energyResetPulseActive = false;
      prevSinricEnergyRst = false;
    }
  } else if (deviceId == SINRIC_SECURITY_ID) {
    securityArmed = state;
    if (!securityArmed) intruderAlarm = false;
    prevSinricSecurity = securityArmed;
    publishEvent(String("SinricPro: Mode keamanan ") + (state ? "DIAKTIFKAN." : "DINONAKTIFKAN."));
  } else if (deviceId == SINRIC_AC_ID) {
    acAuto = false; acOn = state;
    prevSinricAc = acOn;
    publishEvent(String("SinricPro: AC ") + (state ? "DINYALAKAN." : "DIMATIKAN."));
  } else if (deviceId == SINRIC_FAN_ID) {
    fanAuto = false; fanOn = state;
    prevSinricFan = fanOn;
    publishEvent(String("SinricPro: Kipas ventilasi ") + (state ? "DINYALAKAN." : "DIMATIKAN."));
  } else if (deviceId == SINRIC_TANK_PUMP_ID) {
    tankAuto = false; tankPumpOn = state;
    prevSinricTankPump = tankPumpOn;
    publishEvent(String("SinricPro: Pompa tandon ") + (state ? "DINYALAKAN." : "DIMATIKAN."));
  } else if (deviceId == SINRIC_SOIL_PUMP_ID) {
    soilAuto = false; soilPumpOn = state;
    prevSinricSoilPump = soilPumpOn;
    publishEvent(String("SinricPro: Pompa tanaman ") + (state ? "DINYALAKAN." : "DIMATIKAN."));
  } else if (deviceId == SINRIC_TRASH_ID) {
    trashOpen = state;
    if (trashOpen) trashOpenMs = millis();
    prevSinricTrash = trashOpen;
    publishEvent(String("SinricPro: Tempat sampah ") + (state ? "DIBUKA (4 dtk)." : "DITUTUP."));
  } else if (deviceId == SINRIC_AUTO_MODE_ID) {
    motionAuto = gasAlarmAuto = acAuto = curtainAuto = fanAuto = tankAuto = soilAuto = state;
    if (!state) { motionLightOn = false; gasAlarm = false; }
    prevSinricAutoMode = isAllAutoActive();
    publishEvent(String("SinricPro: Mode otomatis ") + (state ? "AKTIF." : "NONAKTIF."));
  } else if (deviceId == SINRIC_AWAY_MODE_ID) {
    if (state) {
      lightOn = false; acAuto = false; acOn = false;
      curtainAuto = false; curtainOpen = false;
      fanAuto = false; fanOn = false;
      doorLocked = true; securityArmed = true;
      publishEvent("SinricPro: Mode Pergi AKTIF.");
    } else {
      securityArmed = false; intruderAlarm = false;
      publishEvent("SinricPro: Mode Pergi NONAKTIF (pintu tetap terkunci).");
    }
    prevSinricAwayMode = isAwayModeActive();
  } else if (deviceId == SINRIC_SCHED_ID) {
    schedEnabled = state;
    prevSinricSched = schedEnabled;
    publishEvent(String("SinricPro: Jadwal WIB ") + (state ? "AKTIF." : "NONAKTIF."));
  }

  Serial.printf("[SinricPro] Switch %s -> %s\r\n", deviceId.c_str(), state ? "ON" : "OFF");
  applyOutputs();
  forceTele = true;
  return true;
}

int registerSinricSwitch(const char* id) {
  if (!isConfigured(id)) return 0;
  SinricProSwitch& dev = SinricPro[id];
  dev.onPowerState(onSinricSwitchPower);
  return 1;
}

bool syncSinricSwitch(const char* id, bool currentVal, bool& prevVal, unsigned long now) {
  if (!isConfigured(id) || currentVal == prevVal) return false;
  SinricProSwitch& dev = SinricPro[id];
  if (dev.sendPowerStateEvent(currentVal)) prevVal = currentVal;
  lastSinricSyncMs = now;
  return true;
}

// ===================== INISIALISASI & SINKRONISASI SINRIC PRO =====================
void setupSinricPro() {
  if (!isConfigured(SINRIC_APP_KEY) || !isConfigured(SINRIC_APP_SECRET)) {
    sinricEnabled = false;
    Serial.println("[SinricPro] Kredensial masih placeholder. Sinric Pro dilewati (MQTT aktif).");
    return;
  }

  int registeredCount = 0;

  if (isConfigured(SINRIC_LIGHT_ID)) {
    SinricProLight& dev = SinricPro[SINRIC_LIGHT_ID];
    dev.onPowerState(onSinricLightPower);
    registeredCount++;
  }
  if (isConfigured(SINRIC_LOCK_ID)) {
    SinricProLock& dev = SinricPro[SINRIC_LOCK_ID];
    dev.onLockState(onSinricLockState);
    registeredCount++;
  }
  if (isConfigured(SINRIC_CURTAIN_ID)) {
    SinricProBlinds& dev = SinricPro[SINRIC_CURTAIN_ID];
    dev.onPowerState(onSinricCurtainPower);
    dev.onRangeValue(onSinricCurtainRange);
    dev.onAdjustRangeValue(onSinricCurtainAdjustRange);
    registeredCount++;
  }

  registeredCount += registerSinricSwitch(SINRIC_MOTION_AUTO_ID);
  registeredCount += registerSinricSwitch(SINRIC_ENERGY_RST_ID);
  registeredCount += registerSinricSwitch(SINRIC_SECURITY_ID);
  registeredCount += registerSinricSwitch(SINRIC_AC_ID);
  registeredCount += registerSinricSwitch(SINRIC_FAN_ID);
  registeredCount += registerSinricSwitch(SINRIC_TANK_PUMP_ID);
  registeredCount += registerSinricSwitch(SINRIC_SOIL_PUMP_ID);
  registeredCount += registerSinricSwitch(SINRIC_TRASH_ID);
  registeredCount += registerSinricSwitch(SINRIC_AUTO_MODE_ID);
  registeredCount += registerSinricSwitch(SINRIC_AWAY_MODE_ID);
  registeredCount += registerSinricSwitch(SINRIC_SCHED_ID);

  if (registeredCount == 0) {
    sinricEnabled = false;
    Serial.println("[SinricPro] Belum ada Device ID diisi. Sinric Pro dilewati (MQTT aktif).");
    return;
  }

  SinricPro.onConnected([]() {
    sinricConnected = true;
    sinricInitialSynced = false;
    Serial.println("[SinricPro] Terhubung ke Sinric Pro Cloud!");
    publishEvent("SinricPro Cloud terhubung (kendali suara HP siap).");
  });

  SinricPro.onDisconnected([]() {
    sinricConnected = false;
    Serial.println("[SinricPro] Terputus dari Sinric Pro Cloud (auto-reconnect).");
  });

  SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
  sinricEnabled = true;
  Serial.printf("[SinricPro] Aktif dengan %d perangkat virtual terdaftar.\r\n", registeredCount);
}

// Sinkronisasi balik status lokal (Web Dashboard / MQTT / Jadwal / Hysteresis) -> Sinric Pro / Google Home
// Mengirim maksimal 1 event per SINRIC_SYNC_INTERVAL_MS agar tidak terjadi flood atau rate-limit.
void syncSinricStates(unsigned long now) {
  if (!sinricEnabled || !sinricConnected || !SinricPro.isConnected()) return;

  if (!sinricInitialSynced) {
    snapshotSinricShadowStates();
    sinricInitialSynced = true;
    return;
  }

  if (energyResetPulseActive && (now - energyResetPulseMs >= 1500UL)) {
    energyResetPulseActive = false;
  }

  if (now - lastSinricSyncMs < SINRIC_SYNC_INTERVAL_MS) return;

  // Pemulihan status kunci pintu ke LOCKED di Google Home setelah penolakan buka via suara
  if (forceLockResync && (now - forceLockResyncMs >= 2000UL)) {
    if (isConfigured(SINRIC_LOCK_ID)) {
      SinricProLock& dev = SinricPro[SINRIC_LOCK_ID];
      if (dev.sendLockStateEvent(doorLocked)) {
        prevSinricLock = doorLocked;
        forceLockResync = false;
        lastSinricSyncMs = now;
      }
      return;
    }
    forceLockResync = false;
  }

  if (isConfigured(SINRIC_LIGHT_ID) && lightOn != prevSinricLight) {
    SinricProLight& dev = SinricPro[SINRIC_LIGHT_ID];
    if (dev.sendPowerStateEvent(lightOn)) prevSinricLight = lightOn;
    lastSinricSyncMs = now;
    return;
  }

  if (isConfigured(SINRIC_LOCK_ID) && doorLocked != prevSinricLock) {
    SinricProLock& dev = SinricPro[SINRIC_LOCK_ID];
    if (dev.sendLockStateEvent(doorLocked)) prevSinricLock = doorLocked;
    lastSinricSyncMs = now;
    return;
  }

  if (isConfigured(SINRIC_CURTAIN_ID) && curtainOpen != prevSinricCurtain) {
    SinricProBlinds& dev = SinricPro[SINRIC_CURTAIN_ID];
    bool okRange = dev.sendRangeValueEvent(curtainOpen ? 100 : 0);
    bool okPower = dev.sendPowerStateEvent(curtainOpen);
    if (okRange || okPower) prevSinricCurtain = curtainOpen;
    lastSinricSyncMs = now;
    return;
  }

  if (syncSinricSwitch(SINRIC_AC_ID, acOn, prevSinricAc, now)) return;
  if (syncSinricSwitch(SINRIC_FAN_ID, fanOn, prevSinricFan, now)) return;
  if (syncSinricSwitch(SINRIC_SECURITY_ID, securityArmed, prevSinricSecurity, now)) return;
  if (syncSinricSwitch(SINRIC_MOTION_AUTO_ID, motionAuto, prevSinricMotionAuto, now)) return;
  if (syncSinricSwitch(SINRIC_TANK_PUMP_ID, tankPumpOn, prevSinricTankPump, now)) return;
  if (syncSinricSwitch(SINRIC_SOIL_PUMP_ID, soilPumpOn, prevSinricSoilPump, now)) return;
  if (syncSinricSwitch(SINRIC_TRASH_ID, trashOpen, prevSinricTrash, now)) return;
  if (syncSinricSwitch(SINRIC_ENERGY_RST_ID, energyResetPulseActive, prevSinricEnergyRst, now)) return;
  if (syncSinricSwitch(SINRIC_AUTO_MODE_ID, isAllAutoActive(), prevSinricAutoMode, now)) return;
  if (syncSinricSwitch(SINRIC_AWAY_MODE_ID, isAwayModeActive(), prevSinricAwayMode, now)) return;
  if (syncSinricSwitch(SINRIC_SCHED_ID, schedEnabled, prevSinricSched, now)) return;
}

// #14 Pengurai Perintah Suara (Web Speech API via MQTT)
void handleVoiceCommand(String cmd) {
  cmd.toLowerCase();
  cmd.trim();
  Serial.println("[VOICE] Perintah diterima: " + cmd);

  if (cmd.indexOf("matikan semua") >= 0 || cmd.indexOf("semua mati") >= 0) {
    setAllOff();
    publishEvent("Suara: Seluruh subsistem & otomatisasi DIMATIKAN.");
  } else if (cmd.indexOf("matikan lampu") >= 0 || cmd.indexOf("lampu mati") >= 0 || cmd.indexOf("light off") >= 0) {
    lightOn = false;
    publishEvent("Suara: Lampu utama DIMATIKAN.");
  } else if (cmd.indexOf("nyalakan lampu") >= 0 || cmd.indexOf("hidupkan lampu") >= 0 || cmd.indexOf("light on") >= 0) {
    lightOn = true;
    publishEvent("Suara: Lampu utama DINYALAKAN.");
  } else if (cmd.indexOf("matikan ac") >= 0 || cmd.indexOf("ac off") >= 0) {
    acAuto = false; acOn = false;
    publishEvent("Suara: AC DIMATIKAN (Manual).");
  } else if (cmd.indexOf("nyalakan ac") >= 0 || cmd.indexOf("hidupkan ac") >= 0 || cmd.indexOf("ac on") >= 0) {
    acAuto = false; acOn = true;
    publishEvent("Suara: AC DINYALAKAN (Manual).");
  } else if (cmd.indexOf("buka tirai") >= 0 || cmd.indexOf("open curtain") >= 0) {
    curtainAuto = false; curtainOpen = true;
    publishEvent("Suara: Tirai DIBUKA.");
  } else if (cmd.indexOf("tutup tirai") >= 0 || cmd.indexOf("close curtain") >= 0) {
    curtainAuto = false; curtainOpen = false;
    publishEvent("Suara: Tirai DITUTUP.");
  } else if (cmd.indexOf("nyalakan kipas") >= 0 || cmd.indexOf("nyalakan ventilasi") >= 0) {
    fanAuto = false; fanOn = true;
    publishEvent("Suara: Ventilasi/kipas DINYALAKAN.");
  } else if (cmd.indexOf("matikan kipas") >= 0 || cmd.indexOf("matikan ventilasi") >= 0) {
    fanAuto = false; fanOn = false;
    publishEvent("Suara: Ventilasi/kipas DIMATIKAN.");
  } else if (cmd.indexOf("kunci pintu") >= 0 || cmd.indexOf("lock door") >= 0) {
    doorLocked = true;
    publishEvent("Suara: Pintu DIKUNCI.");
  } else if (cmd.indexOf("buka tempat sampah") >= 0 || cmd.indexOf("open trash") >= 0) {
    trashOpen = true;
    trashOpenMs = millis();
    publishEvent("Suara: Tutup tempat sampah DIBUKA.");
  } else if (cmd.indexOf("siram tanaman") >= 0) {
    soilAuto = false; soilPumpOn = true;
    publishEvent("Suara: Pompa penyiram tanaman DINYALAKAN.");
  } else if (cmd.indexOf("hentikan siram") >= 0 || cmd.indexOf("matikan pompa tanaman") >= 0) {
    soilAuto = false; soilPumpOn = false;
    publishEvent("Suara: Pompa penyiram tanaman DIMATIKAN.");
  } else if (cmd.indexOf("aktifkan keamanan") >= 0 || cmd.indexOf("mode siaga") >= 0) {
    securityArmed = true;
    publishEvent("Suara: Mode keamanan DIAKTIFKAN.");
  } else if (cmd.indexOf("matikan keamanan") >= 0 || cmd.indexOf("nonaktifkan keamanan") >= 0) {
    securityArmed = false; intruderAlarm = false;
    publishEvent("Suara: Mode keamanan DINONAKTIFKAN.");
  } else if (cmd.indexOf("mode otomatis") >= 0) {
    motionAuto = gasAlarmAuto = acAuto = curtainAuto = fanAuto = tankAuto = soilAuto = true;
    publishEvent("Suara: Seluruh mode otomatis DIAKTIFKAN.");
  } else if (cmd.indexOf("buka pintu") >= 0) {
    publishEvent("Keamanan: Gunakan PIN di dashboard untuk membuka kunci pintu.");
  } else {
    publishEvent("Suara tidak dikenali: " + cmd);
  }

  applyOutputs();
  forceTele = true;
}

void readSensorsAndAutomate(unsigned long now) {
  // #2 PIR Motion
  pirDetected = (digitalRead(PIN_PIR) == HIGH);
  if (motionAuto) {
    if (pirDetected) {
      lastMotionMs = now;
      motionLightOn = true;
    } else if (motionLightOn && (now - lastMotionMs >= 5000UL)) {
      motionLightOn = false;
    }
  }

  // #3 Energy Monitoring (pembacaan pasif)
  int rawEnergy = analogRead(PIN_ENERGY_ADC);
  currentA = (rawEnergy / 4095.0) * 10.0;
  powerW = currentA * 220.0;
  if (lastEnergyMs > 0) {
    float dtSec = (now - lastEnergyMs) / 1000.0;
    energyKwh += (powerW / 1000.0) * (dtSec / 3600.0);
  }
  lastEnergyMs = now;

  // #6 Door & Window Switches (INPUT_PULLUP: LOW = tertutup, HIGH = terbuka)
  doorOpen = (digitalRead(PIN_DOOR_SW) == HIGH);
  windowOpen = (digitalRead(PIN_WINDOW_SW) == HIGH);

  // #5 Intruder Detection
  if (securityArmed && (doorOpen || windowOpen || pirDetected)) {
    if (!intruderAlarm) {
      intruderAlarm = true;
      publishEvent("ALARM! Terdeteksi intrusi pada pintu/jendela/ruangan.");
    }
  } else if (!securityArmed) {
    intruderAlarm = false;
  }

  // #7 Smoke & Gas (pembacaan selalu aktif; alarm hanya bunyi jika Auto Alarm ON)
  int rawGas = analogRead(PIN_GAS_ADC);
  gasPct = constrain(map(rawGas, 400, 3600, 0, 100), 0, 100);
  if (gasAlarmAuto) {
    if (gasPct > 70 && !gasAlarm) {
      gasAlarm = true;
      publishEvent("BAHAYA! Gas/asap melewati ambang 70%.");
    } else if (gasPct < 35 && gasAlarm) {
      gasAlarm = false;
      publishEvent("AMAN: Konsentrasi gas/asap turun di bawah 35%.");
    }
  } else {
    gasAlarm = false;
  }

  // #8 DHT22 (minimal jeda baca 2000 ms)
  if (now - lastDhtMs >= 2000UL) {
    lastDhtMs = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) tempC = t;
    if (!isnan(h)) humPct = h;
  }
  if (acAuto) {
    if (tempC > 28.0) acOn = true;
    else if (tempC < 25.5) acOn = false;
  }

  // #9 Smart Curtain
  int rawLdr = analogRead(PIN_LDR_ADC);
  lightPct = constrain(map(rawLdr, 4095, 0, 0, 100), 0, 100);
  if (curtainAuto) {
    if (lightPct > 65) curtainOpen = true;
    else if (lightPct < 35) curtainOpen = false;
  }

  // #10 Smart Ventilation (Exhaust Fan)
  if (fanAuto) {
    if (gasAlarm || gasPct > 50 || humPct > 75.0 || tempC > 30.0) fanOn = true;
    else if (gasPct < 35 && humPct < 65.0 && tempC < 28.0) fanOn = false;
  }

  // #11 Water Tank Monitoring
  tankPct = readUltrasonicTankPct();
  if (tankAuto) {
    if (tankPct < 25) tankPumpOn = true;
    else if (tankPct >= 90) tankPumpOn = false;
  }

  // #12 Plant Watering
  int rawSoil = analogRead(PIN_SOIL_ADC);
  soilPct = constrain(map(rawSoil, 0, 4095, 0, 100), 0, 100);
  if (soilAuto) {
    if (soilPct < 35) soilPumpOn = true;
    else if (soilPct >= 70) soilPumpOn = false;
  }

  // #13 Smart Trash Bin (Pushbutton LOW = objek mendekat)
  bool btnNow = digitalRead(PIN_TRASH_BTN);
  if (btnNow == LOW && lastTrashBtn == HIGH) {
    trashOpen = true;
    trashOpenMs = now;
    forceTele = true;
  }
  lastTrashBtn = btnNow;
  if (trashOpen && (now - trashOpenMs >= 4000UL)) {
    trashOpen = false;
    forceTele = true;
  }

  applyOutputs();
}

// #16 Penjadwalan Harian Otomatis (NTP WIB)
void checkSchedules() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 10)) return;

  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
  currentTimeStr = String(buf);

  if (!schedEnabled) return;

  int minuteKey = timeinfo.tm_yday * 1440 + timeinfo.tm_hour * 60 + timeinfo.tm_min;
  if (minuteKey == lastSchedMinuteKey) return;
  lastSchedMinuteKey = minuteKey;

  if (currentTimeStr == schedLightOn) {
    lightOn = true; publishEvent("Jadwal: Lampu utama ON (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedLightOff) {
    lightOn = false; publishEvent("Jadwal: Lampu utama OFF (" + currentTimeStr + ").");
  }
  if (currentTimeStr == schedCurtainOpen) {
    curtainAuto = false; curtainOpen = true; publishEvent("Jadwal: Tirai BUKA (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedCurtainClose) {
    curtainAuto = false; curtainOpen = false; publishEvent("Jadwal: Tirai TUTUP (" + currentTimeStr + ").");
  }
  if (currentTimeStr == schedWaterOn) {
    soilAuto = false; soilPumpOn = true; publishEvent("Jadwal: Penyiraman tanaman ON (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedWaterOff) {
    soilPumpOn = false; publishEvent("Jadwal: Penyiraman tanaman OFF (" + currentTimeStr + ").");
  }

  applyOutputs();
  forceTele = true;
}

// #15 Tampilan LCD 16x2 I2C (4 halaman bergantian)
void updateLCD() {
  lcd.clear();
  if (gasAlarm) {
    lcd.setCursor(0, 0); lcd.print("!! GAS DANGER !!");
    lcd.setCursor(0, 1); lcd.print("Level: " + String(gasPct) + "%");
    return;
  }
  if (intruderAlarm) {
    lcd.setCursor(0, 0); lcd.print("!! INTRUSION !!");
    lcd.setCursor(0, 1); lcd.print("D:" + String(doorOpen) + " W:" + String(windowOpen) + " P:" + String(pirDetected));
    return;
  }

  if (lcdPage == 0) {
    lcd.setCursor(0, 0); lcd.print("JAM " + currentTimeStr + " L:" + (lightOn ? "ON" : "OF"));
    lcd.setCursor(0, 1); lcd.print("P:" + String((int)powerW) + "W Gas:" + String(gasPct) + "%");
  } else if (lcdPage == 1) {
    lcd.setCursor(0, 0); lcd.print("T:" + String(tempC, 1) + "C H:" + String((int)humPct) + "%");
    lcd.setCursor(0, 1); lcd.print("AC:" + String(acOn ? "ON" : "OF") + " FAN:" + String(fanOn ? "ON" : "OF"));
  } else if (lcdPage == 2) {
    lcd.setCursor(0, 0); lcd.print("Tandon:" + String(tankPct) + "% P:" + (tankPumpOn ? "ON" : "OF"));
    lcd.setCursor(0, 1); lcd.print("Tanah :" + String(soilPct) + "% P:" + (soilPumpOn ? "ON" : "OF"));
  } else {
    lcd.setCursor(0, 0); lcd.print("Pintu:" + String(doorLocked ? "LOCK" : "OPEN") + " S:" + (securityArmed ? "ARM" : "OFF"));
    lcd.setCursor(0, 1); lcd.print("Tirai:" + String(curtainOpen ? "BUKA" : "TUP ") + " D:" + String(doorOpen));
  }
  lcdPage = (lcdPage + 1) % 4;
}

void publishTelemetry() {
  if (!client.connected()) return;
  char payload[384];
  snprintf(
    payload, sizeof(payload),
    "{\"l\":%d,\"ml\":%d,\"ma\":%d,\"mp\":%d,\"pw\":%d,\"kwh\":%.3f,\"dl\":%d,\"sec\":%d,\"ia\":%d,"
    "\"do\":%d,\"wo\":%d,\"gp\":%d,\"ga\":%d,\"gaa\":%d,\"tc\":%.1f,\"hu\":%.1f,\"ac\":%d,\"aca\":%d,"
    "\"lp\":%d,\"co\":%d,\"ca\":%d,\"fn\":%d,\"fna\":%d,\"tk\":%d,\"tp\":%d,\"tka\":%d,"
    "\"sl\":%d,\"sp\":%d,\"sa\":%d,\"to\":%d,\"t\":\"%s\",\"ns\":%d}",
    lightOn, motionLightOn, motionAuto, pirDetected, (int)powerW, energyKwh, doorLocked, securityArmed, intruderAlarm,
    doorOpen, windowOpen, gasPct, gasAlarm, gasAlarmAuto, tempC, humPct, acOn, acAuto,
    lightPct, curtainOpen, curtainAuto, fanOn, fanAuto, tankPct, tankPumpOn, tankAuto,
    soilPct, soilPumpOn, soilAuto, trashOpen, currentTimeStr.c_str(), schedEnabled
  );
  String teleTopic = "praktikum/" + DEVICE_ID + "/telemetry";
  client.publish(teleTopic.c_str(), payload);
}

void callback(char* topic, byte* payload, unsigned int length) {
  String topik = String(topic);
  String pesan = "";
  for (unsigned int i = 0; i < length; i++) pesan += (char)payload[i];
  pesan.trim();

  if (topik.endsWith("/voice")) { handleVoiceCommand(pesan); return; }
  if (topik.endsWith("/all_off")) {
    setAllOff();
    publishEvent("Semua subsistem & mode otomatis DIMATIKAN.");
    return;
  }

  if (topik.endsWith("/light")) lightOn = (pesan == "1");
  else if (topik.endsWith("/motion_auto")) {
    motionAuto = (pesan == "1");
    if (!motionAuto) motionLightOn = false;
  } else if (topik.endsWith("/gas_auto")) {
    gasAlarmAuto = (pesan == "1");
    if (!gasAlarmAuto) gasAlarm = false;
  } else if (topik.endsWith("/energy_reset")) {
    energyKwh = 0.0;
    publishEvent("Meter energi (kWh) direset ke 0.000.");
  } else if (topik.endsWith("/door_lock")) {
    if (pesan == "LOCK") {
      doorLocked = true;
      publishEvent("Pintu dikunci.");
    } else if (pesan == ("PIN:" + DOOR_PIN)) {
      doorLocked = false;
      publishEvent("PIN benar: Kunci pintu dibuka.");
    } else {
      publishEvent("PIN salah! Kunci pintu tetap aktif.");
    }
  } else if (topik.endsWith("/security")) {
    securityArmed = (pesan == "1");
    if (!securityArmed) intruderAlarm = false;
  } else if (topik.endsWith("/ac")) { acAuto = false; acOn = (pesan == "1"); }
  else if (topik.endsWith("/ac_auto")) {
    acAuto = (pesan == "1");
    if (!acAuto) acOn = false;
  } else if (topik.endsWith("/curtain")) { curtainAuto = false; curtainOpen = (pesan == "1"); }
  else if (topik.endsWith("/curtain_auto")) {
    curtainAuto = (pesan == "1");
    if (!curtainAuto) curtainOpen = false;
  } else if (topik.endsWith("/fan")) { fanAuto = false; fanOn = (pesan == "1"); }
  else if (topik.endsWith("/fan_auto")) {
    fanAuto = (pesan == "1");
    if (!fanAuto) fanOn = false;
  } else if (topik.endsWith("/tank_pump")) { tankAuto = false; tankPumpOn = (pesan == "1"); }
  else if (topik.endsWith("/tank_auto")) {
    tankAuto = (pesan == "1");
    if (!tankAuto) tankPumpOn = false;
  } else if (topik.endsWith("/soil_pump")) { soilAuto = false; soilPumpOn = (pesan == "1"); }
  else if (topik.endsWith("/soil_auto")) {
    soilAuto = (pesan == "1");
    if (!soilAuto) soilPumpOn = false;
  } else if (topik.endsWith("/trash")) {
    if (pesan == "OPEN") { trashOpen = true; trashOpenMs = millis(); }
    else trashOpen = false;
  } else if (topik.endsWith("/sched_en")) {
    schedEnabled = (pesan == "1");
  } else if (topik.endsWith("/schedule")) {
    schedLightOn      = extractJsonStr(pesan, "lightOn", schedLightOn);
    schedLightOff     = extractJsonStr(pesan, "lightOff", schedLightOff);
    schedCurtainOpen  = extractJsonStr(pesan, "curtainOpen", schedCurtainOpen);
    schedCurtainClose = extractJsonStr(pesan, "curtainClose", schedCurtainClose);
    schedWaterOn      = extractJsonStr(pesan, "waterOn", schedWaterOn);
    schedWaterOff     = extractJsonStr(pesan, "waterOff", schedWaterOff);
    lastSchedMinuteKey = -1;
    publishEvent("Jadwal otomatisasi berhasil diperbarui.");
  }

  applyOutputs();
  forceTele = true;
}

void setup_wifi() {
  Serial.print("Menghubungkan ke Wi-Fi ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print("."); }
  Serial.println("\nWi-Fi Terhubung! IP: " + WiFi.localIP().toString());
  // Sinkronisasi waktu WIB (UTC+7 = 25200 detik)
  configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");
}

void tryReconnectWiFi(unsigned long now) {
  if (WiFi.status() == WL_CONNECTED) return;
  if (lastWifiAttemptMs != 0 && (now - lastWifiAttemptMs < WIFI_RETRY_INTERVAL_MS)) return;
  lastWifiAttemptMs = now;
  Serial.println("[WiFi] Terputus, mencoba menghubungkan ulang...");
  WiFi.reconnect();
}

// Non-blocking MQTT reconnect agar tidak menghambat SinricPro.handle() maupun sensor
void tryReconnectMQTT(unsigned long now) {
  if (client.connected()) return;
  if (WiFi.status() != WL_CONNECTED) return;
  if (lastMqttAttemptMs != 0 && (now - lastMqttAttemptMs < MQTT_RETRY_INTERVAL_MS)) return;

  lastMqttAttemptMs = now;
  Serial.print("[MQTT] Menghubungkan ke HiveMQ...");
  String clientId = "ESP32SmartHome-" + String(random(0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    Serial.println(" Terhubung!");
    String sub = "praktikum/" + DEVICE_ID + "/cmd/#";
    client.subscribe(sub.c_str());
    Serial.println("[MQTT] Subscribe: " + sub);
    forceTele = true;
  } else {
    Serial.print(" Gagal rc=");
    Serial.println(client.state());
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0); lcd.print("Smart Home IoT");
  lcd.setCursor(0, 1); lcd.print("Connecting WiFi");

  pinMode(PIN_LIGHT, OUTPUT);
  pinMode(PIN_MOTION_LED, OUTPUT);
  pinMode(PIN_AC_LED, OUTPUT);
  pinMode(PIN_FAN_LED, OUTPUT);
  pinMode(PIN_TANK_PUMP, OUTPUT);
  pinMode(PIN_SOIL_PUMP, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_TANK_TRIG, OUTPUT);
  pinMode(PIN_TANK_ECHO, INPUT);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_DOOR_SW, INPUT_PULLUP);
  pinMode(PIN_WINDOW_SW, INPUT_PULLUP);
  pinMode(PIN_TRASH_BTN, INPUT_PULLUP);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  srvDoor.setPeriodHertz(50);
  srvCurtain.setPeriodHertz(50);
  srvTrash.setPeriodHertz(50);
  srvDoor.attach(PIN_SERVO_DOOR, 500, 2400);
  srvCurtain.attach(PIN_SERVO_CURTAIN, 500, 2400);
  srvTrash.attach(PIN_SERVO_TRASH, 500, 2400);

  dht.begin();
  // Pastikan semua aktuator dan mode otomatis dalam keadaan mati saat boot
  setAllOff();

  setup_wifi();

  client.setServer(mqtt_server, mqtt_port);
  client.setBufferSize(768);
  client.setKeepAlive(60);
  client.setCallback(callback);

  // Inisialisasi koneksi WebSocket keluar Sinric Pro (paralel dengan MQTT)
  setupSinricPro();
  tryReconnectMQTT(millis());

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Sistem Siap!");
  lcd.setCursor(0, 1); lcd.print(sinricEnabled ? "MQTT+SinricPro" : "MQTT Mode Only");
  delay(800);
}

void loop() {
  unsigned long now = millis();

  tryReconnectWiFi(now);
  tryReconnectMQTT(now);
  if (client.connected()) client.loop();

  if (sinricEnabled) {
    SinricPro.handle();
    syncSinricStates(now);
  }

  if (now - lastSensorMs >= 300UL) {
    lastSensorMs = now;
    readSensorsAndAutomate(now);
    checkSchedules();
  }

  if (now - lastLcdMs >= 2500UL) {
    lastLcdMs = now;
    updateLCD();
  }

  if ((forceTele && (now - lastTeleMs >= 200UL)) || (now - lastTeleMs >= 1500UL)) {
    lastTeleMs = now;
    forceTele = false;
    publishTelemetry();
  }
}
