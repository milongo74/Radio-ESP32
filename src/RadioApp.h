#pragma once

#include "AudioEngine.h"
#include "ConfigStorage.h"
#include "DisplayManager.h"
#include "InputController.h"
#include "Stations.h"
#include "WeatherService.h"

class RadioApp {
public:
    void setup();
    void loop();

private:
    AudioEngine      m_audio;
    DisplayManager   m_display;
    InputController  m_input;
    ConfigStorage    m_config;
    WeatherService   m_weather;

    bool m_standby = true;
    bool m_wifiWasConnected = false;
    bool m_otaStarted = false;
    bool m_otaInProgress = false;
    char m_lastAudioInfo[128] = {0};
    uint32_t m_lastBeatMs = 0;
    uint32_t m_lastWifiAttemptMs = 0;
    uint32_t m_lastRoamScanMs = 0;
    uint8_t  m_weakWifiCount = 0;

    void connectBestWifi();
    void roamIfBetterAp();
    void setupOta();
    void onInputEvent(InputController::Event ev);
    void onAudioEvent(AudioEngine::State st);
    void onAudioInfo(uint8_t evType, const char* msg);
    void handleSerialCmd(char c);
    void changeStation(int8_t delta);
    void playStation(uint8_t idx);
    void savePreset(uint8_t id);
    void recallPreset(uint8_t id);
    void syncVolume();
};
