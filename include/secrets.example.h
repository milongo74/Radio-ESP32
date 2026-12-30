#pragma once

// Plantilla de credenciales WiFi y daily.json privado.
// Copia este archivo con el nombre "secrets.h" y pon tus datos reales:
#define WIFI_SSID "TU_RED_WIFI"
#define WIFI_PASS "TU_PASSWORD"

// Opcional: segunda red WiFi (persistida en NVS; la radio conecta automaticamente a la que este disponible)
// #define WIFI_SSID2 "TU_SEGUNDA_RED_WIFI"
// #define WIFI_PASS2 "TU_SEGUNDO_PASSWORD"

// Opcional: repositorio privado en GitHub para daily.json (refranes, efemerides y eventos)
// Fine-grained PAT con permiso unicamente Contents: Read-only sobre ese repositorio:
// #define REMOTE_DAILY_URL   "https://raw.githubusercontent.com/milongo74/Radio-ESP32-data/main/daily.json"
// #define REMOTE_DAILY_TOKEN "github_pat_..."

// Opcional: emisoras privadas (inyectadas al final de la lista y persistidas en NVS para sobrevivir a Pull OTA)
// #define PRIVATE_STATION_NAME     "Radio Abuela"
// #define PRIVATE_STATION_URL      "https://ejemplo.ts.net/mi-stream-privado.mp3"
// #define PRIVATE_STATION_TRIM_DB  (0)
// #define PRIVATE_STATION_QR       ""
//
// #define PRIVATE_STATION2_NAME    "Radio a la carta"
// #define PRIVATE_STATION2_URL     "https://ejemplo.ts.net/radio-ahora.mp3"
// #define PRIVATE_STATION2_TRIM_DB (0)
// #define PRIVATE_STATION2_QR      "HTTPS://EJEMPLO.TS.NET/P/TOKEN"
