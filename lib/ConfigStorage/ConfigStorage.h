#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "../../include/config.h"

class ConfigStorage {
public:
    static constexpr uint8_t NUM_PRESETS = 5;

    void begin();

    uint8_t station() const { return m_station; }
    const char* stationUrl() const { return m_stationUrl.c_str(); }
    uint8_t volume() const { return m_volume; }
    uint8_t preset(uint8_t idx) const { return (idx < NUM_PRESETS) ? m_presets[idx] : 0; }
    uint8_t getPreset(uint8_t idx) const { return preset(idx); }
    const char* presetUrl(uint8_t idx) const { return (idx < NUM_PRESETS) ? m_presetUrls[idx].c_str() : ""; }

    void setStation(uint8_t idx);
    void setStationUrl(const char* url);
    void setVolume(uint8_t vol);
    void setPreset(uint8_t idx, uint8_t stationIdx);
    void setPresetUrl(uint8_t idx, const char* url);

    // Credenciales WiFi persistidas en NVS (fallback a secrets.h)
    const char* wifiSsid() const;
    const char* wifiPass() const;
    const char* wifiSsid2() const;
    const char* wifiPass2() const;
    bool hasCustomWifi() const { return m_wifiSsid.length() > 0; }
    bool hasWifi2() const { return strlen(wifiSsid2()) > 0; }
    void setWifiCredentials(const String& ssid, const String& pass);
    void clearWifiCredentials();

    // Emisoras privadas persistidas en NVS (sembradas desde secrets.h para sobrevivir a Pull OTA)
    const char* privateStationName() const { return m_privStName.c_str(); }
    const char* privateStationUrl()  const { return m_privStUrl.c_str(); }
    int8_t      privateStationTrimDb() const { return m_privStTrimDb; }
    const char* privateStationQr()   const { return m_privStQr.c_str(); }

    const char* privateStation2Name() const { return m_privSt2Name.c_str(); }
    const char* privateStation2Url()  const { return m_privSt2Url.c_str(); }
    int8_t      privateStation2TrimDb() const { return m_privSt2TrimDb; }
    const char* privateStation2Qr()   const { return m_privSt2Qr.c_str(); }

    // Contenido diario privado persistido en NVS (sembrado desde secrets.h para sobrevivir a Pull OTA)
    const char* dailyUrl()   const { return m_dailyUrl.c_str(); }
    const char* dailyToken() const { return m_dailyToken.c_str(); }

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
    static const char KEY_STATION_URL[];
    static const char KEY_VOLUME[];
    static const char KEY_PRESETS[];
    static const char KEY_PRESET_URL_PREFIX[];
    static const char KEY_WIFI_SSID[];
    static const char KEY_WIFI_PASS[];
    static const char KEY_WIFI2_SSID[];
    static const char KEY_WIFI2_PASS[];
    static const char KEY_OTA_PENDING[];
    static const char KEY_OTA_FAILS[];
    static const char KEY_PRIV_ST_NAME[];
    static const char KEY_PRIV_ST_URL[];
    static const char KEY_PRIV_ST_TRIM[];
    static const char KEY_PRIV_ST_QR[];
    static const char KEY_PRIV2_ST_NAME[];
    static const char KEY_PRIV2_ST_URL[];
    static const char KEY_PRIV2_ST_TRIM[];
    static const char KEY_PRIV2_ST_QR[];
    static const char KEY_DAILY_URL[];
    static const char KEY_DAILY_TOKEN[];

    Preferences m_prefs;
    uint8_t m_station = DEFAULT_STATION;
    String m_stationUrl;
    uint8_t m_volume = DEFAULT_VOLUME;
    uint8_t m_presets[NUM_PRESETS] = {0};
    String m_presetUrls[NUM_PRESETS];
    bool m_stationUrlDirty = false;
    bool m_presetUrlDirty[NUM_PRESETS] = {false};

    String m_wifiSsid;
    String m_wifiPass;
    String m_wifi2Ssid;
    String m_wifi2Pass;
    String m_privStName;
    String m_privStUrl;
    String m_privStQr;
    int8_t m_privStTrimDb = 0;

    String m_privSt2Name;
    String m_privSt2Url;
    String m_privSt2Qr;
    int8_t m_privSt2TrimDb = 0;

    String m_dailyUrl;
    String m_dailyToken;

    bool m_dirty = false;
    uint32_t m_dirtySince = 0;
    static constexpr uint32_t WRITE_DELAY_MS = 1000;
};
