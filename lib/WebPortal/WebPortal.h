#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <functional>

#include "ConfigStorage.h"

class WebPortal {
public:
    struct AudioDiag {
        uint32_t bufFilled = 0;
        uint32_t bufFree = 0;
        uint32_t bufMin = 0;
        uint32_t bitRate = 0;
        uint8_t  channels = 0;
        uint8_t  bps = 0;
        const char* codec = "";
        uint32_t dspSamples = 0;
        int16_t  pcmPeak = 0;
        int16_t  outPeak = 0;
        uint32_t clipCount = 0;
        uint8_t  volume = 0;
        int8_t   trimDb = 0;
        char     log[10][96] = {{0}};
        uint8_t  logCount = 0;
    };

    struct Callbacks {
        std::function<void()> onRequestOtaCheck;
        std::function<void()> onRequestStationsSync;
        std::function<void(uint8_t mode)> onSetEqMode;
        std::function<uint8_t()> getEqMode;
        std::function<uint32_t()> getSampleRate;
        std::function<void(AudioDiag&)> getAudioDiag;
        std::function<void()> onWebOtaStart;
        std::function<void(unsigned int done, unsigned int total)> onWebOtaProgress;
        std::function<void()> onWebOtaSuccess;
        std::function<void(const char* err)> onWebOtaError;
        std::function<const char*()> getCurrentStationName;
        std::function<const char*()> getLastOtaStatus;
    };

    void begin(ConfigStorage* cfg, const Callbacks& cbs);
    void loop();

    void startRescueAp();
    void stopRescueAp();
    bool isRescueApActive() const { return m_apActive; }
    bool isUploadInProgress() const { return m_uploadInProgress; }

private:
    ConfigStorage* m_cfg = nullptr;
    Callbacks m_cbs;

    WebServer m_server{80};
    DNSServer m_dns;

    bool m_started = false;
    bool m_apActive = false;
    bool m_uploadInProgress = false;
    bool m_uploadOk = false;
    size_t m_uploadWritten = 0;
    size_t m_uploadTotal = 0;
    uint8_t m_lastPct = 255;

    bool m_rebootPending = false;
    uint32_t m_rebootAtMs = 0;

    void scheduleReboot(uint32_t delayMs);
    void handleRoot();
    void handleStatus();
    void handleScan();
    void handleSaveWifi();
    void handleResetWifi();
    void handleCheckOta();
    void handleSyncStations();
    void handleSetEq();
    void handleReboot();
    void handleUploadFinish();
    void handleUploadData();
    void handleNotFound();
};
