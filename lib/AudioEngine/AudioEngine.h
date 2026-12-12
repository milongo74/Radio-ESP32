#pragma once

#include <Arduino.h>
#include <Audio.h>
#include <atomic>
#include <functional>

#include "../../include/config.h"

class AudioEngine {
public:
    enum class State { Stopped, Connecting, Playing };

    using StateHandler = std::function<void(State)>;
    using InfoHandler  = std::function<void(uint8_t code, const char* text)>;

    static AudioEngine* instance();

    AudioEngine();
    void begin();
    void loop();

    void play(const char* url);
    void stop();
    void setVolume(uint8_t vol);
    void setTone(int8_t low, int8_t mid, int8_t high);
    void setStationTrimDb(int8_t trimDb);  // solo atenuacion, ver DSP_STATION_TRIM_*

    uint8_t volume()        { return m_targetVol.load(std::memory_order_relaxed); }
    bool isRunning()        { return m_runningCache.load(std::memory_order_relaxed); }
    State state()           { return m_state.load(std::memory_order_acquire); }
    uint32_t sampleRate()   { return m_rateCache.load(std::memory_order_relaxed); }
    uint32_t bitRate()      { return m_bitRateCache.load(std::memory_order_relaxed); }
    uint8_t  channels()     { return m_channelsCache.load(std::memory_order_relaxed); }
    uint8_t  bitsPerSample(){ return m_bpsCache.load(std::memory_order_relaxed); }
    const char* codecName() { return m_codecCache.load(std::memory_order_relaxed); }
    uint32_t bufferFilled() { return m_bufFilledCache.load(std::memory_order_relaxed); }
    uint32_t bufferFree()   { return m_bufFreeCache.load(std::memory_order_relaxed); }
    uint32_t bufferMin();
    uint32_t dbgSamples();
    int16_t  dbgPcmPeak();
    int16_t  dbgOutPeak();
    uint32_t dbgClipCount();
    uint8_t  dbgCopyLog(char out[][96], uint8_t maxItems);

    void setStateHandler(StateHandler h) { m_stateHandler = h; }
    void setInfoHandler(InfoHandler h)   { m_infoHandler = h; }

    void handleInfoText(const char* text);
    void handleStationName(const char* name);
    void handleStreamTitle(const char* title);

private:
    static void taskEntry(void* param);
    void taskLoop();
    void setState(State st);
    void performFadeOut();

    Audio*             m_audio = nullptr;
    std::atomic<State> m_state{State::Stopped};
    StateHandler       m_stateHandler;
    InfoHandler        m_infoHandler;

    char                      m_url[256] = {0};
    bool                      m_active   = false;
    std::atomic<uint8_t>      m_targetVol{DEFAULT_VOLUME};
    std::atomic<int8_t>       m_stationTrimDb{0};
    std::atomic<bool>         m_runningCache{false};
    std::atomic<uint32_t>     m_rateCache{0};
    std::atomic<uint32_t>     m_bitRateCache{0};
    std::atomic<uint8_t>      m_channelsCache{0};
    std::atomic<uint8_t>      m_bpsCache{0};
    std::atomic<const char*>  m_codecCache{""};
    std::atomic<uint32_t>     m_bufFilledCache{0};
    std::atomic<uint32_t>     m_bufFreeCache{0};
    std::atomic<uint32_t>     m_bufMinCache{0xFFFFFFFFUL};

    // Control de rampa anti-chasquido (Anti-pop)
    uint8_t  m_currentVol      = DEFAULT_VOLUME;
    bool     m_fadeInPending   = false;
    bool     m_fadingIn        = false;
    uint32_t m_fadeInStartMs   = 0;
    uint32_t m_lastFadeStepMs  = 0;
    uint8_t  m_warmupFrames    = 0;
};
