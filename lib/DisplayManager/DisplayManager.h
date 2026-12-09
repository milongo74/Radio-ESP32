#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <time.h>

#include "../../include/config.h"

class DisplayManager {
public:
    void begin();
    void update(uint32_t now);

    void setWifi(bool on);
    void setBufferPercent(uint8_t pct);

    void renderStation(uint8_t index, uint8_t count, const char* name);
    void setStationInfo(uint8_t index, uint8_t count, const char* name);
    void showStandby();
    void wake();
    void showVolume(uint8_t vol);
    void showPresetSaved(uint8_t presetNum, const char* stationName);

    void showOtaProgress(unsigned int progress, unsigned int total);
    void showOtaSuccess();
    void showOtaError(const char* err);
    void showRescueAp(const char* ssid, const char* ip);
    void showStatusMessage(const char* title, const char* line1, const char* line2 = nullptr);

    void setWeather(bool valid, float temp, uint8_t condition);
    void setWeatherYecla(bool valid, float temp, uint8_t condition);
    void setSunTimes(int vigoSunriseMin, int vigoSunsetMin, int yeclaSunriseMin = 0, int yeclaSunsetMin = 0);

private:
    enum class Overlay : uint8_t {
        None,
        Volume,
        PresetSaved,
    };

    U8G2_SH1106_128X64_NONAME_F_SW_I2C m_disp{
        U8G2_R0, PIN_OLED_SCL, PIN_OLED_SDA, U8X8_PIN_NONE};

    bool m_present = false;
    bool m_wifi = false;
    uint8_t m_bufferPercent = 0;

    bool m_standby = false;

    uint8_t m_stationIndex = 0;
    uint8_t m_stationCount = 0;
    char m_stationName[48] = {0};

    Overlay m_overlay = Overlay::None;
    uint8_t m_overlayValue = 0;
    uint32_t m_overlayUntil = 0;
    bool m_volOverlayDrawn = false;
    uint32_t m_lastVolDrawMs = 0;

    int8_t m_lastMin = -1;
    int8_t m_lastSec = -1;
    uint32_t m_lastClockCheckMs = 0;
    uint8_t m_currentStandbyFace = 0xFF;
    bool m_inNightPowerSave = false;
    int8_t m_currentStandbyContrast = -1;

    bool m_weatherValid = false;
    float m_weatherTemp = 14.0f;
    uint8_t m_weatherCondition = 1;
    bool m_weatherYeclaValid = false;
    float m_weatherYeclaTemp = 15.0f;
    uint8_t m_weatherYeclaCondition = 6;

    int m_vigoSunriseMin = 8 * 60 + 48;
    int m_vigoSunsetMin = 19 * 60 + 51;
    int m_yeclaSunriseMin = 8 * 60 + 14;
    int m_yeclaSunsetMin = 19 * 60 + 25;

    bool m_dirty = true;

    void draw();
    void drawStandby(uint32_t nowMs);
    void drawFullStandbyFace(uint8_t faceIdx, const struct tm& ti);
    void drawDigitalClockV(int centerX, const struct tm& ti);
    void drawAnalogClock(int cx, int cy, const struct tm& ti);
    void drawHand(int cx, int cy, float angleRad, int r, int thickness);
    void drawStaticWeather(int centerX, const struct tm& ti);

    void drawStatusLine();
    void drawWrappedCentered(const char* text);
    void drawVolumeBar(uint8_t vol);
    void drawPresetSaved(uint8_t presetNum);
    void drawWeatherIcon(int16_t x, int16_t y, uint8_t condition, bool isNight = false);
};