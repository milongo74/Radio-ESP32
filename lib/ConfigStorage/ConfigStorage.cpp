#include "ConfigStorage.h"

#include "../../include/config.h"

const char ConfigStorage::NVS_NAMESPACE[]   = "radio";
const char ConfigStorage::KEY_STATION[]     = "station";
const char ConfigStorage::KEY_VOLUME[]      = "volume";
const char ConfigStorage::KEY_EQ_MODE[]     = "eq_mode";
const char ConfigStorage::KEY_PRESETS[]     = "presets";
const char ConfigStorage::KEY_WIFI_SSID[]   = "wifi_ssid";
const char ConfigStorage::KEY_WIFI_PASS[]   = "wifi_pass";
const char ConfigStorage::KEY_OTA_PENDING[]  = "ota_pend";
const char ConfigStorage::KEY_OTA_FAILS[]    = "ota_fails";
const char ConfigStorage::KEY_PRIV_ST_NAME[] = "priv_st_name";
const char ConfigStorage::KEY_PRIV_ST_URL[]  = "priv_st_url";
const char ConfigStorage::KEY_PRIV_ST_TRIM[] = "priv_st_trim";

void ConfigStorage::begin() {
    m_prefs.begin(NVS_NAMESPACE, false);
    uint8_t listVer = m_prefs.getUChar("listVer", 0);
    if (listVer != 12) {
        m_prefs.putUChar("listVer", 12);
        m_prefs.putUChar(KEY_STATION, 0);
    }
    m_station = m_prefs.getUChar(KEY_STATION, DEFAULT_STATION);
    m_volume  = m_prefs.getUChar(KEY_VOLUME, DEFAULT_VOLUME);
    m_eqMode  = m_prefs.getUChar(KEY_EQ_MODE, DEFAULT_EQ_MODE);
    if (m_station >= STATION_COUNT_MAX) m_station = DEFAULT_STATION;
    if (m_volume  > VOLUME_STEPS)       m_volume  = VOLUME_STEPS;
    if (m_eqMode  > 3)                  m_eqMode  = DEFAULT_EQ_MODE;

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

    // Cargar credenciales WiFi desde NVS
    m_wifiSsid = m_prefs.getString(KEY_WIFI_SSID, "");
    m_wifiPass = m_prefs.getString(KEY_WIFI_PASS, "");

    // Sembrar NVS automáticamente la primera vez si el firmware compilado trae credenciales reales
    // (así futuros firmwares compilados en GitHub Actions sin secrets.h conservan el WiFi de Vigo)
    if (m_wifiSsid.length() == 0 && strcmp(WIFI_SSID, "TU_RED_WIFI") != 0 && strlen(WIFI_SSID) > 0) {
        m_wifiSsid = WIFI_SSID;
        m_wifiPass = WIFI_PASS;
        m_prefs.putString(KEY_WIFI_SSID, m_wifiSsid);
        m_prefs.putString(KEY_WIFI_PASS, m_wifiPass);
        Serial.printf("[cfg] Credenciales WiFi iniciales guardadas en NVS (SSID: %s)\n", m_wifiSsid.c_str());
    }

    // Cargar emisora privada desde NVS y actualizarla si el firmware compilado trae una en secrets.h
    m_privStName   = m_prefs.getString(KEY_PRIV_ST_NAME, "");
    m_privStUrl    = m_prefs.getString(KEY_PRIV_ST_URL, "");
    m_privStTrimDb = m_prefs.getChar(KEY_PRIV_ST_TRIM, 0);
    if (strlen(PRIVATE_STATION_NAME) > 0 && strlen(PRIVATE_STATION_URL) >= 8) {
        int8_t compiledTrim = (int8_t)PRIVATE_STATION_TRIM_DB;
        if (m_privStName != PRIVATE_STATION_NAME || m_privStUrl != PRIVATE_STATION_URL || m_privStTrimDb != compiledTrim) {
            m_privStName   = PRIVATE_STATION_NAME;
            m_privStUrl    = PRIVATE_STATION_URL;
            m_privStTrimDb = compiledTrim;
            m_prefs.putString(KEY_PRIV_ST_NAME, m_privStName);
            m_prefs.putString(KEY_PRIV_ST_URL, m_privStUrl);
            m_prefs.putChar(KEY_PRIV_ST_TRIM, m_privStTrimDb);
            Serial.printf("[cfg] Emisora privada guardada en NVS: %s (trim=%+d dB)\n",
                          m_privStName.c_str(), (int)m_privStTrimDb);
        }
    }

    m_dirty = false;
}

const char* ConfigStorage::wifiSsid() const {
    if (m_wifiSsid.length() > 0) return m_wifiSsid.c_str();
    return WIFI_SSID;
}

const char* ConfigStorage::wifiPass() const {
    if (m_wifiSsid.length() > 0) return m_wifiPass.c_str();
    return WIFI_PASS;
}

void ConfigStorage::setWifiCredentials(const String& ssid, const String& pass) {
    m_wifiSsid = ssid;
    m_wifiPass = pass;
    m_prefs.putString(KEY_WIFI_SSID, m_wifiSsid);
    m_prefs.putString(KEY_WIFI_PASS, m_wifiPass);
    Serial.printf("[cfg] Nuevas credenciales WiFi guardadas en NVS (SSID: %s)\n", m_wifiSsid.c_str());
}

void ConfigStorage::clearWifiCredentials() {
    m_wifiSsid = "";
    m_wifiPass = "";
    m_prefs.remove(KEY_WIFI_SSID);
    m_prefs.remove(KEY_WIFI_PASS);
    Serial.println("[cfg] Credenciales WiFi personalizadas borradas (usando secrets.h)");
}

bool ConfigStorage::isOtaPending() const {
    return const_cast<Preferences&>(m_prefs).getBool(KEY_OTA_PENDING, false);
}

void ConfigStorage::setOtaPending(bool pending) {
    m_prefs.putBool(KEY_OTA_PENDING, pending);
    if (pending) {
        m_prefs.putUChar(KEY_OTA_FAILS, 0);
    }
}

uint8_t ConfigStorage::incrementOtaBootFails() {
    uint8_t fails = m_prefs.getUChar(KEY_OTA_FAILS, 0);
    if (fails < 255) fails++;
    m_prefs.putUChar(KEY_OTA_FAILS, fails);
    return fails;
}

void ConfigStorage::clearOtaPending() {
    m_prefs.putBool(KEY_OTA_PENDING, false);
    m_prefs.putUChar(KEY_OTA_FAILS, 0);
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

void ConfigStorage::setEqMode(uint8_t mode) {
    mode %= 4;
    if (mode == m_eqMode) return;
    m_eqMode = mode;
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
    m_prefs.putUChar(KEY_EQ_MODE, m_eqMode);
    m_prefs.putBytes(KEY_PRESETS, m_presets, sizeof(m_presets));
    m_dirty = false;
}
