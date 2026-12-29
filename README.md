# Smart Home IoT — 16 Subsistem (ESP32 Wokwi + Sinric Pro + MQTT)

Proyek Praktikum IoT (BAB 12): integrasi **16 subsistem Smart Home** berbasis **ESP32 DevKit V1** di simulator **Wokwi** yang terhubung secara paralel (*non-blocking*) ke **Sinric Pro Cloud** (untuk kendali suara via **Google Home / Gemini / Google Assistant**) dan **HiveMQ MQTT Broker** (untuk pemantauan dan kendali dua arah melalui **Web Dashboard `index.html`**).

---

## Diagram Alur Komunikasi

```mermaid
flowchart LR
    HP["HP (Gemini / Google Assistant)"]
    GH["Google Home App"]
    SP["Sinric Pro Cloud (WebSocket)"]
    ESP["ESP32 DevKit V1 (Wokwi)"]
    MQTT["HiveMQ MQTT Broker (broker.hivemq.com)"]
    WEB["Web Dashboard (index.html)"]
    LCD["LCD 16x2 I2C (0x27) & Aktuator"]

    HP -->|"Perintah suara (Hey Google)"| GH
    GH -->|"Integrasi Works with Google"| SP
    SP -->|"Kontrol perangkat"| ESP
    ESP -->|"Sinkronisasi status balik"| SP
    ESP <-->|"MQTT TCP 1883 (Pub/Sub + JSON)"| MQTT
    MQTT <-->|"MQTT over WebSockets (WSS 8884)"| WEB
    WEB -->|"Web Speech API (id-ID)"| MQTT
    ESP -->|"PWM / Digital / Alarm"| LCD
```

### Alur Sinkronisasi Dua Arah

* **HP → Wokwi → Web**: Perintah suara diterima **Gemini / Google Assistant** → diteruskan ke **Google Home** → dikirim ke **Sinric Pro Cloud** → diterima **ESP32 (Wokwi)** untuk menggerakkan aktuator (LED/Servo) → ESP32 mengirim telemetri JSON ke **HiveMQ MQTT** → **Web Dashboard (`index.html`)** memperbarui status kartu otomatis.
* **Web → Wokwi → HP**: Tombol ditekan pada **`index.html`** → dikirim via **HiveMQ MQTT** ke topik `praktikum/<DEVICE_ID>/cmd/...` → diproses **ESP32** → `syncSinricStates()` mengirim status balik ke **Sinric Pro Cloud** → ikon perangkat di aplikasi **Google Home** ikut berubah.

---

## Daftar File Repositori

| File | Fungsi |
| :--- | :--- |
| `sketch.ino` | Firmware utama ESP32 (16 subsistem, *non-blocking* `millis()`, MQTT `PubSubClient` + `SinricPro`) |
| `diagram.json` | Topologi rangkaian lengkap 74 komponen & 63 koneksi untuk simulator Wokwi |
| `libraries.txt` | Daftar pustaka Arduino/ESP32 yang dibutuhkan Wokwi |
| `partitions.csv` | Skema partisi **Huge APP (3 MB)** agar gabungan library Wi-Fi + Sinric Pro + MQTT muat dikompilasi |
| `index.html` | Web Dashboard terpusat (MQTT.js, grafik beban daya, jadwal NTP WIB, keypad PIN, Web Speech API) |
| `README.md` | Dokumentasi arsitektur, pemetaan pin, dan panduan pengujian |

---

## Pemetaan 16 Subsistem, Pin ESP32 & Sinric Pro

| No | Subsistem Smart Home | Komponen Wokwi | Pin ESP32 | Tipe Sinric Pro | Konstanta ID di `sketch.ino` |
| :---: | :--- | :--- | :--- | :--- | :--- |
| 1 | Smart Lighting | LED Kuning + R 220 Ω | `D2` | Light | `SINRIC_LIGHT_ID` |
| 2 | Motion-Based Lighting | PIR + LED Putih | `D32` / `D12` | Switch | `SINRIC_MOTION_AUTO_ID` |
| 3 | Smart Energy Monitoring | Potentiometer 1 | `D34` (ADC1) | Switch (aksi reset) | `SINRIC_ENERGY_RST_ID` |
| 4 | Smart Door Lock | Micro Servo 1 | `D25` | Lock | `SINRIC_LOCK_ID` |
| 5 | Smart Intruder Detection | Piezo Buzzer | `D23` | Switch | `SINRIC_SECURITY_ID` |
| 6 | Door & Window Monitoring | 2x Slide Switch | `D14` / `D15` | *(sensor status)* | — |
| 7 | Smoke & Gas Detection | Gas Sensor (MQ-2) | `VN` (`39`) | *(sensor bahaya)* | — |
| 8 | Temperature Control (AC) | DHT22 + LED Biru | `D4` / `RX2` (`16`) | Switch | `SINRIC_AC_ID` |
| 9 | Smart Curtain | LDR + Micro Servo 2 | `VP` (`36`) / `D26` | Blinds | `SINRIC_CURTAIN_ID` |
| 10 | Smart Ventilation (Fan) | LED Hijau + R 220 Ω | `TX2` (`17`) | Switch | `SINRIC_FAN_ID` |
| 11 | Water Tank Monitoring | HC-SR04 + LED Cyan | `D5` / `D18` / `D19` | Switch | `SINRIC_TANK_PUMP_ID` |
| 12 | Plant Watering | Potentiometer 2 + LED Oranye | `D35` / `D33` | Switch | `SINRIC_SOIL_PUMP_ID` |
| 13 | Smart Trash Bin | Push Button + Micro Servo 3 | `D13` / `D27` | Switch | `SINRIC_TRASH_ID` |
| 14 | Voice Controlled System | Web Speech API + MQTT | Wi-Fi | Jembatan Sinric Pro | — |
| 15 | Centralized Control | LCD 16x2 I2C + Dashboard | `D21` / `D22` | Switch (scene) | `SINRIC_AUTO_MODE_ID`, `SINRIC_AWAY_MODE_ID` |
| 16 | Scheduling Automation | NTP (`pool.ntp.org`, WIB) | Wi-Fi | Switch | `SINRIC_SCHED_ID` |

---

## Pustaka (`libraries.txt`)

```text
PubSubClient
ESP32Servo
DHT sensor library
Adafruit Unified Sensor
LiquidCrystal I2C
SinricPro
ArduinoJson
WebSockets
```

---

## Konfigurasi & Keamanan Kredensial

> **Penting (Security-by-Design):** Jangan pernah menyimpan `SINRIC_APP_KEY`, `SINRIC_APP_SECRET`, seluruh `SINRIC_*_ID` asli, maupun PIN pribadi aktif ke repositori GitHub publik atau proyek Wokwi publik.

1. Di portal [sinric.pro](https://www.google.com/search?q=https%3A%2F%2Fsinric.pro), ambil **App Key**, **App Secret**, dan **Device ID** untuk masing-masing perangkat virtual.
2. Masukkan kredensial tersebut ke `sketch.ino` **hanya saat pengujian lokal/pribadi**.
3. Pastikan kode di repositori publik tetap menggunakan string *placeholder*:

   ```cpp
   #define SINRIC_APP_KEY    "MASUKKAN_APP_KEY"
   #define SINRIC_APP_SECRET "MASUKKAN_APP_SECRET"
   #define SINRIC_LIGHT_ID   "MASUKKAN_LIGHT_DEVICE_ID"
   ```
4. Pada aplikasi **Google Home** di HP, pilih **Devices → + Add → Works with Google → Sinric Pro** lalu login menggunakan akun Sinric Pro Anda.

---

## Cara Menjalankan Simulasi

1. Buka proyek di **Wokwi** (berisi `sketch.ino`, `diagram.json`, `libraries.txt`, dan `partitions.csv`).
2. Klik **Start Simulation**, tunggu hingga Serial Monitor menampilkan:
   * `Wi-Fi Terhubung!`
   * `Subscribe: praktikum/<DEVICE_ID>/cmd/#`
   * `[SINRIC] Terhubung ke Sinric Pro Cloud!`
3. Buka `index.html` di **Google Chrome** (disarankan melalui **Live Server** VS Code atau `python -m http.server 8000` agar fitur mikrofon *Web Speech API* tidak mengalami error jaringan).
4. Pastikan **Device ID** di menu pengaturan `index.html` sama dengan `DEVICE_ID` di `sketch.ino`, dan **Mode Demo Lokal** dalam posisi **OFF**.

---

## Skenario Pengujian Wajib

1. *"Hey Google, nyalakan lampu."* → LED `D2` menyala dan kartu **Lampu Utama** di `index.html` menjadi **ON**.
2. *"Hey Google, matikan lampu."* → LED `D2` padam dan kartu berubah menjadi **OFF**.
3. *"Hey Google, buka tirai."* / *"tutup tirai."* → Servo `D26` bergerak ke `90°` / `0°`.
4. *"Hey Google, nyalakan AC."* / *"nyalakan kipas."* → LED `RX2` atau `TX2` menyala.
5. *"Hey Google, kunci pintu."* → Servo `D25` bergerak ke `0°` (perintah **buka pintu** lewat suara ditolak otomatis demi keamanan — wajib menggunakan PIN di dashboard).
6. **Sinkronisasi balik (Web → Google Home):** Ubah status lampu dari tombol di `index.html`, lalu pastikan ikon lampu di aplikasi **Google Home** ikut berubah otomatis.

---

## Tautan Proyek

* **Simulasi Wokwi (Public):** `<ISI_TAUTAN_WOKWI>`
* **Video Demo YouTube (8–12 menit):** `<ISI_TAUTAN_YOUTUBE>`
