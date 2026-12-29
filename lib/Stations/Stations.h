#pragma once

#include <Arduino.h>

#include "../../include/config.h"

struct Station {
    char name[48];
    char url[192];
    int8_t trimDb;  // ganancia por emisora, solo atenuacion (0 = sin cambio)
    char qrUrl[96]; // URL opcional para mostrar QR persistente en OLED (p. ej. Radio Ahora)
};

// Emisoras privadas opcionales (se inyectan al final de la lista sin exponerse en stations.json público)
void stationsClearPrivate();
void stationsAddPrivate(const char* name, const char* url, int8_t trimDb = 0, const char* qrUrl = "");
void stationsSetPrivate(const char* name, const char* url, int8_t trimDb = 0, const char* qrUrl = "");

// Acceso a la lista dinámica de emisoras (LittleFS /stations.json con respaldo embebido)
void stationsBegin();
uint8_t stationsCount();
const Station& stationGet(uint8_t idx);
int8_t stationsFindByUrl(const char* url);
bool stationsLoadedFromFs();

// Descarga y actualiza stations.json desde URL HTTPS; devuelve true si hubo cambios válidos
bool stationsSyncRemote(const char* url, bool* changedOut = nullptr);
