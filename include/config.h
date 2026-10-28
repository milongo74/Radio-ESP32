#pragma once

// ---- WiFi (las credenciales reales estan en include/secrets.h) ----
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// ---- I2S (MAX98357A) ----
#define PIN_I2S_BCLK 4
#define PIN_I2S_LRC  5
#define PIN_I2S_DOUT 6

// ---- OLED SH1106 (HW I2C) ----
#define PIN_OLED_SCL 9
#define PIN_OLED_SDA 8
#define OLED_ADDR    0x3C

// ---- Botones (cruceta 5 direcciones) ----
#define PIN_BTN_UP   10   // subir volumen
#define PIN_BTN_DOWN 11   // bajar volumen
#define PIN_BTN_OK   12   // power / standby
#define PIN_BTN_PREV 1    // emisora anterior
#define PIN_BTN_NEXT 2    // siguiente emisora

// ---- Botones (5 Presets: GPIO 38-42, libres de PSRAM Octal) ----
#define PIN_PRESET_1 38
#define PIN_PRESET_2 39
#define PIN_PRESET_3 40
#define PIN_PRESET_4 41
#define PIN_PRESET_5 42
#define PRESET_COUNT 5

// ---- Comportamiento ----
#define STATION_COUNT_MAX 20
#define VOLUME_STEPS  21
#define DEFAULT_VOLUME 8
#define DEFAULT_STATION 0

#define NVS_WRITE_DELAY_MS 1000
#define VOLUME_OVERLAY_MS 2000

// ---- Pulsación continua / auto-repetición de botones ----
#define BTN_DEBOUNCE_MS            30    // Antirrebote básico de contacto (ms)
#define BTN_REPEAT_DELAY_MS        280   // Tiempo de pulsación para iniciar repetición continua (ms)
#define BTN_REPEAT_RATE_VOL_MS     65    // Intervalo de repetición de volumen (~15 pasos/s)
#define BTN_REPEAT_RATE_STATION_MS 650   // Intervalo de repetición de emisora (~1.5 emisoras/s)
#define BTN_LONG_PRESS_MS          2000  // Tiempo de pulsación larga para memorizar preset (ms)

// ---- OTA (Actualización inalámbrica) ----
#define OTA_HOSTNAME "radio-esp32"
#define OTA_PORT     3232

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
