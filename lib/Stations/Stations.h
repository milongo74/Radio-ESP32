#pragma once

#include <Arduino.h>

#include "../../include/config.h"

struct Station {
    char name[48];
    char url[192];
    int8_t trimDb;  // ganancia por emisora, solo atenuacion (0 = sin cambio)
};

// Emisora privada opcional (se inyecta al final de la lista sin exponerse en stations.json público)
void stationsSetPrivate(const char* name, const char* url, int8_t trimDb = 0);

// Acceso a la lista dinámica de emisoras (LittleFS /stations.json con respaldo embebido)
void stationsBegin();
uint8_t stationsCount();
const Station& stationGet(uint8_t idx);
bool stationsLoadedFromFs();

// Descarga y actualiza stations.json desde URL HTTPS; devuelve true si hubo cambios válidos
bool stationsSyncRemote(const char* url, bool* changedOut = nullptr);
