#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "config.h"

class ConfigStorage {
public:
    void begin();

    uint8_t station() const { return m_station; }
    uint8_t volume() const { return m_volume; }

    void setStation(uint8_t idx);
    void setVolume(uint8_t vol);

    void update();
    void save();

private:
    static const char NVS_NAMESPACE[];
    static const char KEY_STATION[];
    static const char KEY_VOLUME[];

    Preferences m_prefs;
    uint8_t m_station;
    uint8_t m_volume;

    bool m_dirty = false;
    uint32_t m_dirtySince = 0;
    static constexpr uint32_t WRITE_DELAY_MS = 1000;
};
