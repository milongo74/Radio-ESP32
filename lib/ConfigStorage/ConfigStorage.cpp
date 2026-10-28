#include "ConfigStorage.h"

#include "../../include/config.h"

const char ConfigStorage::NVS_NAMESPACE[] = "radio";
const char ConfigStorage::KEY_STATION[] = "station";
const char ConfigStorage::KEY_VOLUME[] = "volume";
const char ConfigStorage::KEY_PRESETS[] = "presets";

void ConfigStorage::begin() {
    m_prefs.begin(NVS_NAMESPACE, false);
    uint8_t listVer = m_prefs.getUChar("listVer", 0);
    if (listVer != 12) {
        m_prefs.putUChar("listVer", 12);
        m_prefs.putUChar(KEY_STATION, 0);
    }
    m_station = m_prefs.getUChar(KEY_STATION, DEFAULT_STATION);
    m_volume  = m_prefs.getUChar(KEY_VOLUME, DEFAULT_VOLUME);
    if (m_station >= STATION_COUNT_MAX) m_station = DEFAULT_STATION;
    if (m_volume  > VOLUME_STEPS)       m_volume  = VOLUME_STEPS;

    size_t readLen = m_prefs.getBytes(KEY_PRESETS, m_presets, sizeof(m_presets));
    if (readLen != sizeof(m_presets)) {
        for (uint8_t i = 0; i < PRESET_COUNT; i++) {
            m_presets[i] = (i < STATION_COUNT_MAX) ? i : DEFAULT_STATION;
        }
        m_prefs.putBytes(KEY_PRESETS, m_presets, sizeof(m_presets));
    } else {
        for (uint8_t i = 0; i < PRESET_COUNT; i++) {
            if (m_presets[i] >= STATION_COUNT_MAX) {
                m_presets[i] = (i < STATION_COUNT_MAX) ? i : DEFAULT_STATION;
            }
        }
    }

    m_dirty = false;
}

void ConfigStorage::setStation(uint8_t idx) {
    if (idx >= STATION_COUNT_MAX) return;
    if (idx == m_station) return;
    m_station = idx;
    m_dirty = true;
    m_dirtySince = millis();
}

void ConfigStorage::setVolume(uint8_t vol) {
    if (vol > VOLUME_STEPS) return;
    if (vol == m_volume) return;
    m_volume = vol;
    m_dirty = true;
    m_dirtySince = millis();
}

void ConfigStorage::setPreset(uint8_t idx, uint8_t stationIdx) {
    if (idx >= PRESET_COUNT) return;
    if (stationIdx >= STATION_COUNT_MAX) return;
    if (m_presets[idx] == stationIdx) return;
    m_presets[idx] = stationIdx;
    m_dirty = true;
    m_dirtySince = millis();
}

void ConfigStorage::update() {
    if (!m_dirty) return;
    if (millis() - m_dirtySince < WRITE_DELAY_MS) return;
    save();
}

void ConfigStorage::save() {
    if (!m_dirty) return;
    m_prefs.putUChar(KEY_STATION, m_station);
    m_prefs.putUChar(KEY_VOLUME, m_volume);
    m_prefs.putBytes(KEY_PRESETS, m_presets, sizeof(m_presets));
    m_dirty = false;
}
