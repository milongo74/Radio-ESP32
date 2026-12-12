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
    uint8_t eqMode() const { return m_eqMode; }
    uint8_t preset(uint8_t idx) const { return (idx < NUM_PRESETS) ? m_presets[idx] : 0; }
    uint8_t getPreset(uint8_t idx) const { return preset(idx); }

    void setStation(uint8_t idx);
    void setVolume(uint8_t vol);
    void setEqMode(uint8_t mode);
    void setPreset(uint8_t idx, uint8_t stationIdx);

    // Credenciales WiFi persistidas en NVS (fallback a secrets.h)
    const char* wifiSsid() const;
    const char* wifiPass() const;
    bool hasCustomWifi() const { return m_wifiSsid.length() > 0; }
    void setWifiCredentials(const String& ssid, const String& pass);
    void clearWifiCredentials();

    // Emisora privada persistida en NVS (sembrada desde secrets.h para sobrevivir a Pull OTA)
    const char* privateStationName() const { return m_privStName.c_str(); }
    const char* privateStationUrl()  const { return m_privStUrl.c_str(); }
    int8_t      privateStationTrimDb() const { return m_privStTrimDb; }

    // Estado de verificación post-OTA para rollback seguro
    bool isOtaPending() const;
    void setOtaPending(bool pending);
    uint8_t incrementOtaBootFails();
    void clearOtaPending();

    void update();
    void save();

private:
    static const char NVS_NAMESPACE[];
    static const char KEY_STATION[];
    static const char KEY_VOLUME[];
    static const char KEY_EQ_MODE[];
    static const char KEY_PRESETS[];
    static const char KEY_WIFI_SSID[];
    static const char KEY_WIFI_PASS[];
    static const char KEY_OTA_PENDING[];
    static const char KEY_OTA_FAILS[];
    static const char KEY_PRIV_ST_NAME[];
    static const char KEY_PRIV_ST_URL[];
    static const char KEY_PRIV_ST_TRIM[];

    Preferences m_prefs;
    uint8_t m_station = DEFAULT_STATION;
    uint8_t m_volume = DEFAULT_VOLUME;
    uint8_t m_eqMode = DEFAULT_EQ_MODE;
    uint8_t m_presets[NUM_PRESETS] = {0};

    String m_wifiSsid;
    String m_wifiPass;
    String m_privStName;
    String m_privStUrl;
    int8_t m_privStTrimDb = 0;

    bool m_dirty = false;
    uint32_t m_dirtySince = 0;
    static constexpr uint32_t WRITE_DELAY_MS = 1000;
};
