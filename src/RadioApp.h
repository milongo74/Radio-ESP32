#pragma once

#include "AudioEngine.h"
#include "ConfigStorage.h"
#include "DailyContent.h"
#include "DisplayManager.h"
#include "InputController.h"
#include "RemoteOta.h"
#include "Stations.h"
#include "WeatherService.h"
#include "WebPortal.h"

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
    DailyContent     m_daily;
    RemoteOta        m_remoteOta;
    WebPortal        m_webPortal;

    bool m_standby = true;
    bool m_wifiWasConnected = false;
    bool m_otaStarted = false;
    bool m_otaInProgress = false;
    bool m_appConfirmed = false;
    bool m_manualRescueAp = false;
    bool m_pendingOtaCheck = false;
    bool m_pendingStationsSync = false;
    bool m_pendingStandbyStationsSync = false;
    bool m_pendingDailySync = false;
    bool m_initialRemoteDone = false;

    char m_lastAudioInfo[128] = {0};
    portMUX_TYPE m_audioMux = portMUX_INITIALIZER_UNLOCKED;
    char m_pendingStreamTitle[128] = {0};
    bool m_streamTitleDirty = false;
    AudioEngine::State m_pendingAudioState = AudioEngine::State::Stopped;
    bool m_audioStateDirty = false;

    uint32_t m_bootMs = 0;
    uint32_t m_wifiConnectedAtMs = 0;
    uint32_t m_wifiDisconnectedSinceMs = 0;
    uint32_t m_lastBeatMs = 0;
    uint32_t m_lastWifiAttemptMs = 0;
    uint32_t m_lastRoamScanMs = 0;
    uint32_t m_lastRemoteCheckMs = 0;
    uint32_t m_lastStationsSyncMs = 0;
    uint32_t m_lastDailySyncMs = 0;
    uint8_t  m_weakWifiCount = 0;
    uint8_t  m_wifiFallbackIdx = 0;

    void connectBestWifi();
    void roamIfBetterAp();
    void setupOta();
    void setupWebPortal();
    void runRemoteStationsSync(bool showUi);
    void runRemoteDailySync();
    void runRemoteOtaCheck(bool force, bool showUi);
    void enterRescueAp(bool manual);
    void exitRescueAp();

    void onInputEvent(InputController::Event ev);
    void onAudioEvent(AudioEngine::State st);
    void onAudioInfo(uint8_t evType, const char* msg);
    void handleSerialCmd(char c);
    void changeStation(int8_t delta);
    void playStation(uint8_t idx);
    void savePreset(uint8_t id);
    bool recallPreset(uint8_t id);
    void syncVolume();
};
