#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <time.h>

#include "../../include/config.h"
#include "../DailyContent/DailyContent.h"

class DisplayManager {
public:
    void begin();
    void update(uint32_t now);

    void setDailyContent(DailyContent* daily) { m_daily = daily; }
    void markDirty() { m_dirty = true; }

    void setWifi(bool on);
    void setBufferPercent(uint8_t pct);
    void setConnecting(bool connecting);
    void setStreamTitle(const char* title);

    void renderStation(uint8_t index, uint8_t count, const char* name, const char* qrUrl = "");
    void setStationInfo(uint8_t index, uint8_t count, const char* name, const char* qrUrl = "");
    void showStandby();
    void wake();
    void showVolume(uint8_t vol);
    void showPresetSaved(uint8_t presetNum, const char* stationName);

    void standbyNavigate(int8_t delta);
    void triggerNightPeek();
    bool isNightPowerSave() const { return m_inNightPowerSave; }

    void showOtaProgress(unsigned int progress, unsigned int total);
    void showOtaSuccess();
    void showOtaError(const char* err);
    void showRescueAp(const char* ssid, const char* ip);
    void showStatusMessage(const char* title, const char* line1, const char* line2 = nullptr);

    void setWeather(bool valid, float temp, uint8_t condition, bool isDay = true);
    void setWeatherYecla(bool valid, float temp, uint8_t condition, bool isDay = true);
    void setSunTimes(int vigoSunriseMin, int vigoSunsetMin, int yeclaSunriseMin = 0, int yeclaSunsetMin = 0);

private:
    enum class Overlay : uint8_t {
        None,
        Volume,
        PresetSaved,
    };

    enum class StandbyView : uint8_t {
        Clock = 0,
        Weather = 1,
        Daily = 2,
    };

    U8G2_SH1106_128X64_NONAME_F_HW_I2C m_disp{
        U8G2_R0, U8X8_PIN_NONE, PIN_OLED_SCL, PIN_OLED_SDA};

    DailyContent* m_daily = nullptr;

    bool m_present = false;
    bool m_wifi = false;
    bool m_connecting = false;
    uint8_t m_bufferPercent = 0;

    bool m_standby = false;

    uint8_t m_stationIndex = 0;
    uint8_t m_stationCount = 0;
    char m_stationName[48] = {0};
    char m_stationQrUrl[96] = {0};
    bool m_qrReady = false;
    uint8_t m_qrSize = 0;
    uint8_t m_qrBits[112] = {0};

    // ICY marquee state
    char m_streamTitle[128] = {0};
    int16_t m_icyScrollPx = 0;
    uint32_t m_icyLastStepMs = 0;
    uint32_t m_icyPauseUntilMs = 0;
    bool m_icyEndPaused = false;

    Overlay m_overlay = Overlay::None;
    uint8_t m_overlayValue = 0;
    uint32_t m_overlayUntil = 0;
    uint32_t m_lastVolDrawMs = 0;

    // Standby carousel & anti-burn-in state
    int8_t m_lastMin = -1;
    uint32_t m_lastClockCheckMs = 0;
    uint8_t m_carouselStep = 0;          // 0..4 (Hora, Clima, Hora, Clima, Diario)
    StandbyView m_activeView = StandbyView::Clock;
    uint32_t m_viewStartedMs = 0;
    uint32_t m_manualHoldUntilMs = 0;
    uint32_t m_dailyTurn = 0;
    uint8_t m_shiftPhase = 0;            // 0..7 orbital pixel-shift
    bool m_inNightPowerSave = false;
    uint32_t m_nightPeekUntilMs = 0;
    int16_t m_appliedContrast = -1;

    // Weather state (Vigo + Yecla)
    bool m_weatherValid = false;
    float m_weatherTemp = 0.0f;
    uint8_t m_weatherCondition = 0;
    bool m_weatherIsDay = true;

    bool m_weatherYeclaValid = false;
    float m_weatherYeclaTemp = 0.0f;
    uint8_t m_weatherYeclaCondition = 0;
    bool m_weatherYeclaIsDay = true;

    int m_vigoSunriseMin = 8 * 60 + 30;
    int m_vigoSunsetMin = 19 * 60 + 30;
    int m_yeclaSunriseMin = 8 * 60 + 0;
    int m_yeclaSunsetMin = 19 * 60 + 0;

    bool m_dirty = true;

    // Helpers
    void applyAdaptiveContrast(const struct tm& ti, bool isStandby, bool isPeek);
    void getPixelShift(int8_t& dx, int8_t& dy, bool compact) const;
    void drawNavArrows(int16_t y);
    void drawDottedHLine(int16_t x, int16_t y, int16_t w);
    void drawDottedVLine(int16_t x, int16_t y, int16_t h);

    // Standby views
    void drawStandby(uint32_t nowMs);
    void drawStandbyView(StandbyView view, const struct tm& ti, bool showArrows);
    void drawStandbyClock(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows);
    void drawStandbyWeather(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows);
    void drawStandbyDaily(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows);

    // Playback & Overlays
    void updateQrCache(const char* qrUrl);
    bool getQrModule(uint8_t x, uint8_t y) const;
    void drawPlayback(uint32_t nowMs);
    void drawPlaybackQr(uint32_t nowMs, const struct tm* ti);
    void drawPlaybackHeader(const struct tm* ti);
    void drawStationNameBalanced(const char* text, int16_t topY, int16_t bottomY, int16_t maxW);
    void drawDynamicDial();
    void drawIcyTicker(uint32_t nowMs);
    void drawVolumeOverlay(uint8_t vol);
    void drawPresetSavedOverlay(uint8_t presetNum);

    // Weather icons & utilities
    void drawWeatherIcon24(int16_t x, int16_t y, uint8_t condition, bool isNight);
    void drawWeatherIcon12(int16_t x, int16_t y, uint8_t condition, bool isNight);
    void drawWrappedUtf8Lines(const char* text, int16_t centerX, int16_t startY, int16_t lineH,
                              int16_t maxW, uint8_t maxLines);
    void drawAutoFitCenteredText(const char* text, int16_t centerX, int16_t topY, int16_t bottomY,
                                 int16_t maxW, uint8_t maxLines, bool heroBold);
};
