#include "ConfigStorage.h"

#include "../../include/config.h"

const char ConfigStorage::NVS_NAMESPACE[]         = "radio";
const char ConfigStorage::KEY_STATION[]           = "station";
const char ConfigStorage::KEY_STATION_URL[]       = "st_url";
const char ConfigStorage::KEY_VOLUME[]            = "volume";
const char ConfigStorage::KEY_PRESETS[]           = "presets";
const char ConfigStorage::KEY_PRESET_URL_PREFIX[] = "preset_u";
const char ConfigStorage::KEY_WIFI_SSID[]   = "wifi_ssid";
const char ConfigStorage::KEY_WIFI_PASS[]   = "wifi_pass";
const char ConfigStorage::KEY_WIFI2_SSID[]  = "wifi2_ssid";
const char ConfigStorage::KEY_WIFI2_PASS[]  = "wifi2_pass";
const char ConfigStorage::KEY_OTA_PENDING[]  = "ota_pend";
const char ConfigStorage::KEY_OTA_FAILS[]    = "ota_fails";
const char ConfigStorage::KEY_PRIV_ST_NAME[]  = "priv_st_name";
const char ConfigStorage::KEY_PRIV_ST_URL[]   = "priv_st_url";
const char ConfigStorage::KEY_PRIV_ST_TRIM[]  = "priv_st_trim";
const char ConfigStorage::KEY_PRIV_ST_QR[]    = "priv_st_qr";
const char ConfigStorage::KEY_PRIV2_ST_NAME[] = "priv2_name";
const char ConfigStorage::KEY_PRIV2_ST_URL[]  = "priv2_url";
const char ConfigStorage::KEY_PRIV2_ST_TRIM[] = "priv2_trim";
const char ConfigStorage::KEY_PRIV2_ST_QR[]   = "priv2_qr";
const char ConfigStorage::KEY_DAILY_URL[]     = "daily_url";
const char ConfigStorage::KEY_DAILY_TOKEN[]   = "daily_tok";

void ConfigStorage::begin() {
    m_prefs.begin(NVS_NAMESPACE, false);
    uint8_t listVer = m_prefs.getUChar("listVer", 0);
    if (listVer != 12) {
        m_prefs.putUChar("listVer", 12);
        m_prefs.putUChar(KEY_STATION, 0);
    }
    m_station = m_prefs.getUChar(KEY_STATION, DEFAULT_STATION);
    m_stationUrl = m_prefs.getString(KEY_STATION_URL, "");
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

    for (uint8_t i = 0; i < NUM_PRESETS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "%s%u", KEY_PRESET_URL_PREFIX, (unsigned)i);
        m_presetUrls[i] = m_prefs.getString(key, "");
        m_presetUrlDirty[i] = false;
    }
    m_stationUrlDirty = false;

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

    // Cargar red WiFi secundaria desde NVS y sembrarla/actualizarla desde secrets.h
    // (así sobrevive a futuros firmwares compilados en GitHub Actions sin secrets.h)
    m_wifi2Ssid = m_prefs.getString(KEY_WIFI2_SSID, "");
    m_wifi2Pass = m_prefs.getString(KEY_WIFI2_PASS, "");
    if (strlen(WIFI_SSID2) > 0 && strcmp(WIFI_SSID2, "TU_SEGUNDA_RED_WIFI") != 0) {
        if (m_wifi2Ssid != WIFI_SSID2 || m_wifi2Pass != WIFI_PASS2) {
            m_wifi2Ssid = WIFI_SSID2;
            m_wifi2Pass = WIFI_PASS2;
            m_prefs.putString(KEY_WIFI2_SSID, m_wifi2Ssid);
            m_prefs.putString(KEY_WIFI2_PASS, m_wifi2Pass);
            Serial.printf("[cfg] Credenciales WiFi secundarias guardadas en NVS (SSID: %s)\n", m_wifi2Ssid.c_str());
        }
    }

    // Cargar emisora privada 1 desde NVS y actualizarla si el firmware compilado trae una en secrets.h
    m_privStName   = m_prefs.getString(KEY_PRIV_ST_NAME, "");
    m_privStUrl    = m_prefs.getString(KEY_PRIV_ST_URL, "");
    m_privStTrimDb = m_prefs.getChar(KEY_PRIV_ST_TRIM, 0);
    m_privStQr     = m_prefs.getString(KEY_PRIV_ST_QR, "");
    if (strlen(PRIVATE_STATION_NAME) > 0 && strlen(PRIVATE_STATION_URL) >= 8) {
        int8_t compiledTrim = (int8_t)PRIVATE_STATION_TRIM_DB;
        if (m_privStName != PRIVATE_STATION_NAME || m_privStUrl != PRIVATE_STATION_URL ||
            m_privStTrimDb != compiledTrim || m_privStQr != PRIVATE_STATION_QR) {
            m_privStName   = PRIVATE_STATION_NAME;
            m_privStUrl    = PRIVATE_STATION_URL;
            m_privStTrimDb = compiledTrim;
            m_privStQr     = PRIVATE_STATION_QR;
            m_prefs.putString(KEY_PRIV_ST_NAME, m_privStName);
            m_prefs.putString(KEY_PRIV_ST_URL, m_privStUrl);
            m_prefs.putChar(KEY_PRIV_ST_TRIM, m_privStTrimDb);
            m_prefs.putString(KEY_PRIV_ST_QR, m_privStQr);
            Serial.printf("[cfg] Emisora privada 1 guardada en NVS: %s (trim=%+d dB)\n",
                          m_privStName.c_str(), (int)m_privStTrimDb);
        }
    }

    // Cargar emisora privada 2 (p. ej. Radio Ahora) desde NVS y sembrarla desde secrets.h
    m_privSt2Name   = m_prefs.getString(KEY_PRIV2_ST_NAME, "");
    m_privSt2Url    = m_prefs.getString(KEY_PRIV2_ST_URL, "");
    m_privSt2TrimDb = m_prefs.getChar(KEY_PRIV2_ST_TRIM, 0);
    m_privSt2Qr     = m_prefs.getString(KEY_PRIV2_ST_QR, "");
    if (strlen(PRIVATE_STATION2_NAME) > 0 && strlen(PRIVATE_STATION2_URL) >= 8) {
        int8_t compiledTrim2 = (int8_t)PRIVATE_STATION2_TRIM_DB;
        if (m_privSt2Name != PRIVATE_STATION2_NAME || m_privSt2Url != PRIVATE_STATION2_URL ||
            m_privSt2TrimDb != compiledTrim2 || m_privSt2Qr != PRIVATE_STATION2_QR) {
            m_privSt2Name   = PRIVATE_STATION2_NAME;
            m_privSt2Url    = PRIVATE_STATION2_URL;
            m_privSt2TrimDb = compiledTrim2;
            m_privSt2Qr     = PRIVATE_STATION2_QR;
            m_prefs.putString(KEY_PRIV2_ST_NAME, m_privSt2Name);
            m_prefs.putString(KEY_PRIV2_ST_URL, m_privSt2Url);
            m_prefs.putChar(KEY_PRIV2_ST_TRIM, m_privSt2TrimDb);
            m_prefs.putString(KEY_PRIV2_ST_QR, m_privSt2Qr);
            Serial.printf("[cfg] Emisora privada 2 guardada en NVS: %s (qr=%s)\n",
                          m_privSt2Name.c_str(), m_privSt2Qr.length() > 0 ? "si" : "no");
        }
    }

    // Cargar configuracion de daily.json desde NVS y sembrarla desde secrets.h
    m_dailyUrl   = m_prefs.getString(KEY_DAILY_URL, "");
    m_dailyToken = m_prefs.getString(KEY_DAILY_TOKEN, "");
    if (strlen(REMOTE_DAILY_URL) >= 8) {
        if (m_dailyUrl != REMOTE_DAILY_URL || m_dailyToken != REMOTE_DAILY_TOKEN) {
            m_dailyUrl   = REMOTE_DAILY_URL;
            m_dailyToken = REMOTE_DAILY_TOKEN;
            m_prefs.putString(KEY_DAILY_URL, m_dailyUrl);
            m_prefs.putString(KEY_DAILY_TOKEN, m_dailyToken);
            Serial.printf("[cfg] Configuracion daily.json guardada en NVS (token=%s)\n",
                          m_dailyToken.length() > 0 ? "si" : "no");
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

const char* ConfigStorage::wifiSsid2() const {
    if (m_wifi2Ssid.length() > 0) return m_wifi2Ssid.c_str();
    return WIFI_SSID2;
}

const char* ConfigStorage::wifiPass2() const {
    if (m_wifi2Ssid.length() > 0) return m_wifi2Pass.c_str();
    return WIFI_PASS2;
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

void ConfigStorage::setStationUrl(const char* url) {
    String next = url ? String(url) : String("");
    if (next == m_stationUrl) return;
    m_stationUrl = next;
    m_stationUrlDirty = true;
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

void ConfigStorage::setPresetUrl(uint8_t idx, const char* url) {
    if (idx >= NUM_PRESETS) return;
    String next = url ? String(url) : String("");
    if (next == m_presetUrls[idx]) return;
    m_presetUrls[idx] = next;
    m_presetUrlDirty[idx] = true;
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
    if (m_stationUrlDirty) {
        m_prefs.putString(KEY_STATION_URL, m_stationUrl);
        m_stationUrlDirty = false;
    }
    m_prefs.putUChar(KEY_VOLUME, m_volume);
    m_prefs.putBytes(KEY_PRESETS, m_presets, sizeof(m_presets));
    for (uint8_t i = 0; i < NUM_PRESETS; i++) {
        if (m_presetUrlDirty[i]) {
            char key[16];
            snprintf(key, sizeof(key), "%s%u", KEY_PRESET_URL_PREFIX, (unsigned)i);
            m_prefs.putString(key, m_presetUrls[i]);
            m_presetUrlDirty[i] = false;
        }
    }
    m_dirty = false;
}
