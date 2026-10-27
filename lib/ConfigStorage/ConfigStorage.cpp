#include "ConfigStorage.h"

#include "../../include/config.h"

const char ConfigStorage::NVS_NAMESPACE[] = "radio";
const char ConfigStorage::KEY_STATION[] = "station";
const char ConfigStorage::KEY_VOLUME[] = "volume";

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

void ConfigStorage::update() {
    if (!m_dirty) return;
    if (millis() - m_dirtySince < WRITE_DELAY_MS) return;
    save();
}

void ConfigStorage::save() {
    if (!m_dirty) return;
    m_prefs.putUChar(KEY_STATION, m_station);
    m_prefs.putUChar(KEY_VOLUME, m_volume);
    m_dirty = false;
}