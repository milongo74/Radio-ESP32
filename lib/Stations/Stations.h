#pragma once

#include <Arduino.h>

#include "../../include/config.h"

struct Station {
    const char* name;
    const char* url;
};

extern const Station STATIONS[STATION_COUNT_MAX];
extern const uint8_t STATION_COUNT;