#pragma once

#include <Arduino.h>
#include <Audio.h>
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
    void beepConfirm();

    uint8_t volume()        { return m_volCache; }
    bool isRunning()        { return m_runningCache; }
    State state()           { return m_state; }
    uint32_t sampleRate()   { return m_rateCache; }
    uint32_t bufferFilled() { return m_bufFilledCache; }
    uint32_t bufferFree()   { return m_bufFreeCache; }
    uint32_t dbgSamples()   { uint32_t v = m_audio.m_dbgSamples; m_audio.m_dbgSamples = 0; return v; }
    int16_t  dbgPcmPeak()   { int16_t v = m_audio.m_dbgPcmPeak; m_audio.m_dbgPcmPeak = 0; return v; }
    int16_t  dbgOutPeak()   { int16_t v = m_audio.m_dbgOutPeak; m_audio.m_dbgOutPeak = 0; return v; }

    void setStateHandler(StateHandler h) { m_stateHandler = h; }
    void setInfoHandler(InfoHandler h)   { m_infoHandler = h; }

    void setBufsize(int ram, int psram) { m_audio.setBufsize(ram, psram); }

    void handleInfoText(const char* text);
    void handleStationName(const char* name);
    void handleStreamTitle(const char* title);

private:
    static void taskEntry(void* param);
    void taskLoop();
    void setState(State st);
    void performFadeOut();
    void playConfirmBeepI2S();
    void suspendI2S();
    void resumeI2S();

    Audio        m_audio;
    bool         m_i2sStopped = false;
    State        m_state = State::Stopped;
    StateHandler m_stateHandler;
    InfoHandler  m_infoHandler;

    char              m_url[256]       = {0};
    volatile bool     m_active         = false;
    volatile uint8_t  m_volCache       = DEFAULT_VOLUME;
    volatile bool     m_runningCache   = false;
    volatile uint32_t m_rateCache      = 0;
    volatile uint32_t m_bufFilledCache = 0;
    volatile uint32_t m_bufFreeCache   = 0;

    // Control de rampa anti-chasquido (Anti-pop)
    uint8_t  m_targetVol       = DEFAULT_VOLUME;
    uint8_t  m_currentVol      = DEFAULT_VOLUME;
    bool     m_fadeInPending   = false;
    bool     m_fadingIn        = false;
    uint32_t m_fadeInStartMs   = 0;
    uint32_t m_lastFadeStepMs  = 0;
    uint8_t  m_warmupFrames    = 0;
};