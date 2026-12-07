#pragma once

#include <Arduino.h>

#include "../../include/config.h"

struct Station {
    char name[48];
    char url[192];
};

// Acceso a la lista dinámica de emisoras (LittleFS /stations.json con respaldo embebido)
void stationsBegin();
uint8_t stationsCount();
const Station& stationGet(uint8_t idx);
bool stationsLoadedFromFs();

// Descarga y actualiza stations.json desde URL HTTPS; devuelve true si hubo cambios válidos
bool stationsSyncRemote(const char* url, bool* changedOut = nullptr);
