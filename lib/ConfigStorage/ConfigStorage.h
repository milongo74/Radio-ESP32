#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "../../include/config.h"

class ConfigStorage {
public:
    static constexpr uint8_t NUM_PRESETS = 5;

    void begin();

    uint8_t station() const { return m_station; }
    uint8_t volume() const { return m_volume; }
    uint8_t preset(uint8_t idx) const { return (idx < NUM_PRESETS) ? m_presets[idx] : 0; }
    uint8_t getPreset(uint8_t idx) const { return preset(idx); }

    void setStation(uint8_t idx);
    void setVolume(uint8_t vol);
    void setPreset(uint8_t idx, uint8_t stationIdx);

    void update();
    void save();

private:
    static const char NVS_NAMESPACE[];
    static const char KEY_STATION[];
    static const char KEY_VOLUME[];
    static const char KEY_PRESETS[];

    Preferences m_prefs;
    uint8_t m_station;
    uint8_t m_volume;
    uint8_t m_presets[NUM_PRESETS];

    bool m_dirty = false;
    uint32_t m_dirtySince = 0;
    static constexpr uint32_t WRITE_DELAY_MS = 1000;
};
