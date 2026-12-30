#pragma once

// ---- WiFi (las credenciales reales estan en include/secrets.h) ----
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

#ifndef WIFI_SSID2
#define WIFI_SSID2 ""
#endif
#ifndef WIFI_PASS2
#define WIFI_PASS2 ""
#endif

// ---- I2S (MAX98357A) ----
#define PIN_I2S_BCLK 4
#define PIN_I2S_LRC  5
#define PIN_I2S_DOUT 6

// ---- OLED SH1106 (HW I2C) ----
#define PIN_OLED_SCL 9
#define PIN_OLED_SDA 8
#define OLED_ADDR    0x3C

// ---- Botones (cruceta 5 direcciones, lado J1: GPIO 10-14) ----
#define PIN_BTN_UP   10   // subir volumen
#define PIN_BTN_DOWN 11   // bajar volumen
#define PIN_BTN_OK   12   // power / standby
#define PIN_BTN_PREV 13   // emisora anterior
#define PIN_BTN_NEXT 14   // siguiente emisora

// ---- Botones (5 Presets, lado J1: GPIO 7, 15-18, libres de PSRAM Octal) ----
#define PIN_PRESET_1 7
#define PIN_PRESET_2 15
#define PIN_PRESET_3 16
#define PIN_PRESET_4 17
#define PIN_PRESET_5 18
#define PRESET_COUNT 5

// ---- Comportamiento ----
#define FW_VERSION        "1.0.0"
#define STATION_COUNT_MAX 32
#define VOLUME_STEPS  21
#define DEFAULT_VOLUME 8
#define DEFAULT_STATION 0

#define NVS_WRITE_DELAY_MS 1000
#define VOLUME_OVERLAY_MS 2000

// ---- Watchdog de audio (recuperacion ante live-lock de decodificador / stream congelado) ----
#define AUDIO_STALL_CONNECT_TIMEOUT_MS 12000UL // Sin muestras PCM tras conectar
#define AUDIO_STALL_PLAYING_TIMEOUT_MS  7000UL // Sin muestras PCM durante reproduccion -> reconectar

// ---- DSP revisable (MAX98357A + driver Nest Mini) ----
// Cada ajuste se puede descartar por separado poniendo su flag a 0.
#define DSP_HIGHPASS_ENABLED        1
#define DSP_HIGHPASS_FC_HZ          90     // paso alto suave de 1 polo; quita excursion sin adelgazar voces
#define DSP_FALLBACK_SAMPLE_RATE_HZ 44100  // solo si aun no se conoce la frecuencia del stream (SR_48K no activo en 3.4.4)

// Ecualizacion fija en modo plano (0/0/0 dB) en AudioEngine::begin().

#define DSP_STATION_TRIM_ENABLED    0
#define DSP_STATION_TRIM_MIN_DB     (-9)   // "trimDb" opcional por emisora en stations.json
#define DSP_STATION_TRIM_MAX_DB     0      // nunca positivo: no se gana nivel a costa de recorte

#define DSP_VOLUME_CEILING_ENABLED  0   // apagado por defecto: no recortar el volumen maximo; el soft clipper ya protege los picos
#define DSP_VOLUME_CEILING_STEP     18     // techo sobre VOLUME_STEPS=21; subir a 21 para desactivar en la practica
#define DSP_PEAK_CEILING_ENABLED    1
#define DSP_PEAK_CEILING_Q15        29204  // ~-1 dBFS, rodilla suave por encima

// ---- Pulsación continua / antirrebote / cooldown de botones ----
#define BTN_DEBOUNCE_VOL_MS        30    // Antirrebote rápido para volumen (UP/DOWN)
#define BTN_DEBOUNCE_NAV_MS        55    // Antirrebote reforzado para emisoras (PREV/NEXT) y presets
#define BTN_DEBOUNCE_POWER_MS      60    // Antirrebote reforzado para botón Power (OK)
#define BTN_REPEAT_DELAY_VOL_MS    180   // Retardo inicial de repetición continua para volumen (ms)
#define BTN_REPEAT_DELAY_STATION_MS 750  // Retardo largo para evitar dobles saltos en PREV/NEXT (ms)
#define BTN_REPEAT_RATE_VOL_MS     45    // Intervalo de repetición de volumen (~22 pasos/s, 0..21 en <1 s)
#define BTN_REPEAT_RATE_STATION_MS 500   // Intervalo de repetición de emisora (2 emisoras/s)
#define BTN_COOLDOWN_STATION_MS    350   // Tiempo muerto tras cambio de emisora/preset (ms)
#define BTN_COOLDOWN_POWER_MS      800   // Tiempo muerto tras pulsar Power/OK (ms)
#define BTN_LONG_PRESS_MS          2000  // Tiempo de pulsación larga para memorizar preset (ms)
#define BTN_RESCUE_HOLD_MS         8000  // Mantener OK 8s para abrir/cerrar portal WiFi de rescate

// ---- OTA local y remoto (GitHub Releases + stations.json + daily.json privado) ----
#define OTA_HOSTNAME "radio-esp32"
#define OTA_PORT     3232

#define REMOTE_OTA_MANIFEST_URL    "https://github.com/milongo74/Radio-ESP32/releases/latest/download/version.json"
#define REMOTE_STATIONS_URL        "https://raw.githubusercontent.com/milongo74/Radio-ESP32/main/stations.json"
#ifndef REMOTE_DAILY_URL
#define REMOTE_DAILY_URL           ""
#endif
#ifndef REMOTE_DAILY_TOKEN
#define REMOTE_DAILY_TOKEN         ""
#endif
#ifndef PRIVATE_STATION_NAME
#define PRIVATE_STATION_NAME       ""
#endif
#ifndef PRIVATE_STATION_URL
#define PRIVATE_STATION_URL        ""
#endif
#ifndef PRIVATE_STATION_TRIM_DB
#define PRIVATE_STATION_TRIM_DB    0
#endif
#ifndef PRIVATE_STATION_QR
#define PRIVATE_STATION_QR         ""
#endif
#ifndef PRIVATE_STATION2_NAME
#define PRIVATE_STATION2_NAME      ""
#endif
#ifndef PRIVATE_STATION2_URL
#define PRIVATE_STATION2_URL       ""
#endif
#ifndef PRIVATE_STATION2_TRIM_DB
#define PRIVATE_STATION2_TRIM_DB   0
#endif
#ifndef PRIVATE_STATION2_QR
#define PRIVATE_STATION2_QR        ""
#endif
#define REMOTE_CHECK_INITIAL_MS    (15UL * 1000UL)             // 15 s tras conectar WiFi
#define REMOTE_CHECK_INTERVAL_MS   (6UL * 60UL * 60UL * 1000UL) // Cada 6 horas en Standby

// ---- Carrusel Standby y Anti-burn-in ----
#define STANDBY_DUR_CLOCK_MS       15000UL
#define STANDBY_DUR_WEATHER_MS     12000UL
#define STANDBY_DUR_DAILY_MS       12000UL
#define STANDBY_MANUAL_HOLD_MS     28000UL  // Pausa de cortesía tras pulsar PREV/NEXT en Standby
#define STANDBY_NIGHT_PEEK_MS      12000UL  // Ojeada nocturna 01:00-06:00 sin despertar audio

// ---- Seguridad Rollback OTA y Portal de Rescate ----
#define OTA_STABLE_CONFIRM_MS      (20UL * 1000UL)             // 20 s conectado a WiFi para confirmar OTA
#define OTA_ROLLBACK_NO_WIFI_MS    (3UL * 60UL * 1000UL)       // 3 min sin WiFi tras OTA -> rollback automático
#define OTA_MAX_BOOT_FAILS         3                           // 3 reinicios sin confirmar -> rollback automático
#define WIFI_RESCUE_TIMEOUT_MS     (2UL * 60UL * 1000UL)       // 2 min sin WiFi -> abre AP de rescate
#define RESCUE_AP_SSID             "Radio-Config"

// ---- NTP y Reloj ----
#define NTP_SERVER1  "pool.ntp.org"
#define NTP_SERVER2  "time.google.com"
#define NTP_TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3" // España peninsular (CET UTC+1 / CEST UTC+2 automático)

// ---- Meteorología (Open-Meteo Vigo y Yecla) ----
#define WEATHER_LATITUDE           42.2328f
#define WEATHER_LONGITUDE          -8.7226f
#define WEATHER_YECLA_LATITUDE     38.6136f
#define WEATHER_YECLA_LONGITUDE    -1.1144f
#define WEATHER_REFRESH_MS         (15 * 60 * 1000UL)     // Consulta cada 15 minutos
#define WEATHER_EXPIRATION_MS      (2 * 60 * 60 * 1000UL) // Ocultar tras 2 horas sin datos válidos
