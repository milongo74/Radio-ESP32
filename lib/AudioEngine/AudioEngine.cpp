#include "AudioEngine.h"

#include <WiFi.h>

#include "../../include/config.h"

static AudioEngine* s_instance = nullptr;

AudioEngine* AudioEngine::instance() { return s_instance; }

// ---------------------------------------------------------------------------------------
//  TAREA DE AUDIO (core 0): toda la I/O de red y decodificación corren aquí, fuera del
//  loop principal. El loop de UI nunca se bloquea con SSL / redirects / buffering.
// ---------------------------------------------------------------------------------------

enum : uint8_t {
    CMD_CONNECT = 1,
    CMD_STOP
};

struct AudioMsg {
    uint8_t cmd;
    char    url[256];
};

static QueueHandle_t s_audioQueue = nullptr;

// ---- DSP por muestra (gancho debil de ESP32-audioI2S 3.4.4, tras volumen y EQ) ----
// Buffer estereo entrelazado int16 a la frecuencia NATIVA del stream: SR_48K no esta
// activo en 3.4.4, asi que no se puede asumir 48 kHz. La frecuencia real la publica
// taskLoop en un atomic y el coeficiente del paso alto se recalcula si cambia.
// Todo es descartable por flags en config.h.
namespace {
std::atomic<int32_t>  s_trimQ15{32768};       // 1.0 en Q15
std::atomic<bool>     s_dspReset{true};
std::atomic<uint32_t> s_streamRateHz{0};      // frecuencia real del stream, 0 = aun desconocida
std::atomic<uint32_t> s_dbgSamples{0};
std::atomic<int32_t>  s_dbgPcmPeak{0};
std::atomic<int32_t>  s_dbgOutPeak{0};
std::atomic<uint32_t> s_dbgClipCount{0};

constexpr uint8_t kLogCap = 10;
portMUX_TYPE s_logMux = portMUX_INITIALIZER_UNLOCKED;
char         s_logRing[kLogCap][96] = {{0}};
uint8_t      s_logHead = 0;
uint8_t      s_logCount = 0;

void pushAudioLog(const char* text) {
    if (!text || !text[0]) return;
    portENTER_CRITICAL(&s_logMux);
    strncpy(s_logRing[s_logHead], text, sizeof(s_logRing[0]) - 1);
    s_logRing[s_logHead][sizeof(s_logRing[0]) - 1] = '\0';
    s_logHead = (s_logHead + 1) % kLogCap;
    if (s_logCount < kLogCap) s_logCount++;
    portEXIT_CRITICAL(&s_logMux);
}
float s_hpPrevIn[2] = {0.0f, 0.0f};
float s_hpPrevOut[2] = {0.0f, 0.0f};
float s_hpAlpha = 1.0f;
uint32_t s_hpRateHz = 0;  // frecuencia para la que esta calculado s_hpAlpha (solo tarea de audio)

void dspResetState() {
    s_hpPrevIn[0] = s_hpPrevIn[1] = 0.0f;
    s_hpPrevOut[0] = s_hpPrevOut[1] = 0.0f;
}

inline int16_t dspSample(int16_t in, int ch) {
    float x = (float)in;
#if DSP_HIGHPASS_ENABLED
    float y = s_hpAlpha * (s_hpPrevOut[ch] + x - s_hpPrevIn[ch]);
    s_hpPrevIn[ch] = x;
    s_hpPrevOut[ch] = y;
    x = y;
#endif
#if DSP_STATION_TRIM_ENABLED
    x = x * (float)s_trimQ15.load(std::memory_order_relaxed) / 32768.0f;
#endif
#if DSP_PEAK_CEILING_ENABLED
    const float thr = (float)DSP_PEAK_CEILING_Q15;
    if (x > thr) {
        x = thr + (x - thr) * 0.25f;   // rodilla suave, no recorte duro
        s_dbgClipCount.fetch_add(1, std::memory_order_relaxed);
    } else if (x < -thr) {
        x = -thr + (x + thr) * 0.25f;
        s_dbgClipCount.fetch_add(1, std::memory_order_relaxed);
    }
#endif
    if (x > 32767.0f) x = 32767.0f;
    if (x < -32768.0f) x = -32768.0f;
    return (int16_t)x;
}
} // namespace

void audio_process_i2s(int16_t* outBuff, int32_t validSamples, bool* continueI2S) {
    // La libreria inicializa continueI2S a false: sin esto, silencio.
    if (continueI2S) *continueI2S = true;
    if (!outBuff || validSamples <= 0) return;
#if DSP_HIGHPASS_ENABLED
    uint32_t rate = s_streamRateHz.load(std::memory_order_relaxed);
    if (rate == 0) rate = DSP_FALLBACK_SAMPLE_RATE_HZ;
    if (rate != s_hpRateHz) {
        // alpha = RC/(RC+dt), RC = 1/(2*pi*fc), con la frecuencia real del stream
        s_hpAlpha = 1.0f / (1.0f + (6.2831853f * DSP_HIGHPASS_FC_HZ / (float)rate));
        s_hpRateHz = rate;
        dspResetState();
    }
#endif
    if (s_dspReset.exchange(false, std::memory_order_relaxed)) dspResetState();
    int32_t localInPeak = 0;
    int32_t localOutPeak = 0;
    for (int32_t i = 0; i < validSamples; ++i) {
        int16_t inL = outBuff[2 * i];
        int16_t inR = outBuff[2 * i + 1];
        int32_t aInL = inL < 0 ? -(int32_t)inL : (int32_t)inL;
        int32_t aInR = inR < 0 ? -(int32_t)inR : (int32_t)inR;
        if (aInL > localInPeak) localInPeak = aInL;
        if (aInR > localInPeak) localInPeak = aInR;

        int16_t oL = dspSample(inL, 0);
        int16_t oR = dspSample(inR, 1);
        outBuff[2 * i]     = oL;
        outBuff[2 * i + 1] = oR;

        int32_t aOutL = oL < 0 ? -(int32_t)oL : (int32_t)oL;
        int32_t aOutR = oR < 0 ? -(int32_t)oR : (int32_t)oR;
        if (aOutL > localOutPeak) localOutPeak = aOutL;
        if (aOutR > localOutPeak) localOutPeak = aOutR;
    }
    s_dbgSamples.fetch_add((uint32_t)validSamples, std::memory_order_relaxed);
    int32_t curIn = s_dbgPcmPeak.load(std::memory_order_relaxed);
    if (localInPeak > curIn) s_dbgPcmPeak.store(localInPeak, std::memory_order_relaxed);
    int32_t curOut = s_dbgOutPeak.load(std::memory_order_relaxed);
    if (localOutPeak > curOut) s_dbgOutPeak.store(localOutPeak, std::memory_order_relaxed);
}

AudioEngine::AudioEngine() { s_instance = this; }

void AudioEngine::begin() {
    s_audioQueue = xQueueCreate(10, sizeof(AudioMsg));
    if (!s_audioQueue) {
        Serial.println("[audio] ERROR: queue creation failed");
        return;
    }

    if (!m_audio) {
        m_audio = new Audio();
    }

    Audio::audio_info_callback = [](Audio::msg_t m) {
        if (!s_instance || !m.msg) return;
        switch (m.e) {
            case Audio::evt_info:
                s_instance->handleInfoText(m.msg);
                break;
            case Audio::evt_name:
                s_instance->handleStationName(m.msg);
                break;
            case Audio::evt_streamtitle:
                s_instance->handleStreamTitle(m.msg);
                break;
            case Audio::evt_eof:
                s_instance->handleStreamTitle("");
                break;
            default:
                break;
        }
    };

    m_audio->setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT);
    m_audio->setAudioTaskCore(1); // Decodificador/I2S en Core 1 (aislado del Wi-Fi en Core 0)
    m_audio->forceMono(true);
    m_audio->setTone(0, 0, 0); // EQ fija en modo plano
    m_audio->setVolumeSteps(VOLUME_STEPS);
    m_targetVol.store(DEFAULT_VOLUME, std::memory_order_relaxed);
    m_currentVol = 0;
    m_audio->setVolume(0, 1);

    xTaskCreatePinnedToCore(
        AudioEngine::taskEntry, "audioplay",
        12288, // stack bytes (margen para TLS + HE-AAC/SBR)
        this,
        1,     // prioridad 1 en Core 0: alimenta TCP/InBuff sin competir con PeriodicTask ni Wi-Fi
        nullptr,
        0      // core 0
    );
}

void AudioEngine::loop() {
    // Toda la lógica de streaming y audio vive en la tarea dedicada.
}

void AudioEngine::taskEntry(void* param) {
    static_cast<AudioEngine*>(param)->taskLoop();
}

void AudioEngine::performFadeOut() {
    if (!m_audio || !m_audio->isRunning() || m_currentVol == 0) {
        if (m_audio) m_audio->setVolume(0, 1);
        m_currentVol = 0;
        return;
    }

    // Rampa descendente suave en ~30-40 ms para evitar discontinuidad DC en el altavoz
    while (m_currentVol > 0) {
        if (m_currentVol > 2) {
            m_currentVol -= 2;
        } else {
            m_currentVol = 0;
        }
        m_audio->setVolume(m_currentVol, 1);
        m_audio->loop();
        vTaskDelay(pdMS_TO_TICKS(4));
        m_audio->loop();
    }
    m_audio->setVolume(0, 1);
    m_currentVol = 0;
    vTaskDelay(pdMS_TO_TICKS(15));
}

void AudioEngine::taskLoop() {
    AudioMsg msg;
    uint32_t lastReconnectAttemptMs = 0;
    uint32_t lastSampleCount = s_dbgSamples.load(std::memory_order_relaxed);
    uint32_t lastAudioProgressMs = millis();
    bool     hasProducedSamples = false;

    for (;;) {
        TickType_t waitTicks = portMAX_DELAY;
        if (m_active) {
            waitTicks = m_runningCache.load(std::memory_order_relaxed) ? 1 : pdMS_TO_TICKS(100);
        }

        if (xQueueReceive(s_audioQueue, &msg, waitTicks) == pdPASS) {
            switch (msg.cmd) {
                case CMD_CONNECT: {
                    // Colapsar comandos CONNECT repetidos si el usuario pulsó rápido varias veces
                    AudioMsg peekMsg;
                    while (xQueuePeek(s_audioQueue, &peekMsg, 0) == pdPASS) {
                        if (peekMsg.cmd == CMD_CONNECT) {
                            xQueueReceive(s_audioQueue, &msg, 0);
                        } else {
                            break;
                        }
                    }

                    performFadeOut();
                    m_audio->stopSong();
                    s_dspReset.store(true, std::memory_order_relaxed);

                    m_audio->setVolume(0, 1);
                    m_currentVol = 0;
                    m_fadeInPending = true;
                    m_fadingIn = false;
                    m_warmupFrames = 0;
                    m_fadeInStartMs = millis();

                    strncpy(m_url, msg.url, sizeof(m_url) - 1);
                    m_url[sizeof(m_url) - 1] = '\0';
                    m_active = true;
                    setState(State::Connecting);
                    Serial.printf("[audio] Conectando a stream: %s\n", m_url);
                    m_audio->connecttohost(m_url);
                    m_runningCache.store(true, std::memory_order_relaxed);
                    lastReconnectAttemptMs = millis();
                    lastSampleCount = s_dbgSamples.load(std::memory_order_relaxed);
                    lastAudioProgressMs = lastReconnectAttemptMs;
                    hasProducedSamples = false;
                    break;
                }

                case CMD_STOP:
                    m_active = false;
                    performFadeOut();
                    m_audio->stopSong();
                    m_runningCache.store(false, std::memory_order_relaxed);
                    m_fadeInPending = false;
                    m_fadingIn = false;
                    m_currentVol = 0;
                    setState(State::Stopped);
                    break;

                default:
                    break;
            }
        }

        if (m_active) {
            if (m_runningCache.load(std::memory_order_relaxed)) {
                // Alimentar el búfer PSRAM agresivamente (especialmente en streams 256 kbps como SomaFM)
                for (int i = 0; i < 16; ++i) {
                    m_audio->loop();
                    if (!m_audio->isRunning() || uxQueueMessagesWaiting(s_audioQueue) > 0) {
                        break;
                    }
                    if (m_audio->inBufferFree() < 4096) {
                        break;
                    }
                }

                // Lógica de Fade-In suave anti-chasquido + volumen atómico ("último gana")
                const uint8_t targetVol = m_targetVol.load(std::memory_order_relaxed);
                if (m_fadeInPending) {
                    uint32_t now = millis();
                    bool streamReady = (m_audio->getSampleRate() > 0 && m_audio->inBufferFilled() >= 8000) ||
                                       (now - m_fadeInStartMs > 3500);

                    if (streamReady) {
                        m_warmupFrames++;
                        if (m_warmupFrames >= 4) {
                            m_fadeInPending = false;
                            m_fadingIn = true;
                            m_lastFadeStepMs = now;
                            if (m_audio->isRunning() && m_state.load(std::memory_order_acquire) != State::Playing) {
                                setState(State::Playing);
                            }
                        }
                    }
                } else if (m_fadingIn) {
                    uint32_t now = millis();
                    if (now - m_lastFadeStepMs >= 8) {
                        m_lastFadeStepMs = now;
                        if (m_currentVol < targetVol) {
                            m_currentVol++;
                            m_audio->setVolume(m_currentVol, 1);
                        } else {
                            m_currentVol = targetVol;
                            m_audio->setVolume(m_currentVol, 1);
                            m_fadingIn = false;
                        }
                    }
                } else if (m_currentVol != targetVol) {
                    m_currentVol = targetVol;
                    m_audio->setVolume(m_currentVol, 1);
                }

                bool running = m_audio->isRunning();
                uint32_t rate = m_audio->getSampleRate();
                uint32_t filled = m_audio->inBufferFilled();
                m_runningCache.store(running, std::memory_order_relaxed);
                m_rateCache.store(rate, std::memory_order_relaxed);
                m_bitRateCache.store(m_audio->getBitRate(), std::memory_order_relaxed);
                m_channelsCache.store(m_audio->getChannels(), std::memory_order_relaxed);
                m_bpsCache.store(m_audio->getBitsPerSample(), std::memory_order_relaxed);
                m_codecCache.store(m_audio->getCodecname(), std::memory_order_relaxed);
                s_streamRateHz.store(rate, std::memory_order_relaxed);
                m_bufFilledCache.store(filled, std::memory_order_relaxed);
                m_bufFreeCache.store(m_audio->inBufferFree(), std::memory_order_relaxed);
                uint32_t prevMin = m_bufMinCache.load(std::memory_order_relaxed);
                if (filled < prevMin) m_bufMinCache.store(filled, std::memory_order_relaxed);

                if (!running) {
                    Serial.println("[audio] Stream interrumpido involuntariamente (caida de conexion/servidor)");
                    setState(State::Connecting);
                    lastReconnectAttemptMs = millis();
                } else {
                    uint32_t now = millis();
                    uint32_t curSamples = s_dbgSamples.load(std::memory_order_relaxed);
                    if (curSamples != lastSampleCount) {
                        lastSampleCount = curSamples;
                        lastAudioProgressMs = now;
                        hasProducedSamples = true;
                    } else {
                        uint32_t stallTimeoutMs = hasProducedSamples
                                                      ? AUDIO_STALL_PLAYING_TIMEOUT_MS
                                                      : AUDIO_STALL_CONNECT_TIMEOUT_MS;
                        if ((uint32_t)(now - lastAudioProgressMs) >= stallTimeoutMs) {
                            const char* reason = hasProducedSamples
                                                     ? "watchdog: sin audio PCM, reconectando"
                                                     : "watchdog: timeout arranque stream, reconectando";
                            Serial.printf("[audio] %s (%lu ms sin muestras)\n",
                                          reason, (unsigned long)(now - lastAudioProgressMs));
                            pushAudioLog(reason);
                            performFadeOut();
                            m_audio->stopSong();
                            s_dspReset.store(true, std::memory_order_relaxed);
                            m_runningCache.store(false, std::memory_order_relaxed);
                            setState(State::Connecting);
                            lastReconnectAttemptMs = now;
                            lastAudioProgressMs = now;
                            hasProducedSamples = false;
                        }
                    }
                }
            } else {
                m_rateCache.store(0, std::memory_order_relaxed);
                s_streamRateHz.store(0, std::memory_order_relaxed);
                m_bufFilledCache.store(0, std::memory_order_relaxed);
                m_bufFreeCache.store(0, std::memory_order_relaxed);

                uint32_t now = millis();
                if (WiFi.isConnected() && (now - lastReconnectAttemptMs >= 2000)) {
                    lastReconnectAttemptMs = now;
                    if (m_url[0] != '\0') {
                        Serial.printf("[audio] Auto-reconexion: reanudando %s\n", m_url);
                        m_audio->stopSong();
                        m_audio->setVolume(0, 1);
                        m_currentVol = 0;
                        m_fadeInPending = true;
                        m_fadingIn = false;
                        m_warmupFrames = 0;
                        m_fadeInStartMs = millis();
                        m_audio->connecttohost(m_url);
                        m_runningCache.store(true, std::memory_order_relaxed);
                        lastSampleCount = s_dbgSamples.load(std::memory_order_relaxed);
                        lastAudioProgressMs = millis();
                        hasProducedSamples = false;
                    }
                }
            }
        } else {
            m_rateCache.store(0, std::memory_order_relaxed);
            s_streamRateHz.store(0, std::memory_order_relaxed);
            m_bufFilledCache.store(0, std::memory_order_relaxed);
            m_bufFreeCache.store(0, std::memory_order_relaxed);
        }
    }
}

void AudioEngine::play(const char* url) {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_CONNECT;
    if (url) strncpy(m.url, url, sizeof(m.url) - 1);
    m.url[sizeof(m.url) - 1] = '\0';
    if (xQueueSend(s_audioQueue, &m, pdMS_TO_TICKS(20)) != pdPASS) {
        Serial.println("[audio] WARN: cola llena al enviar CMD_CONNECT");
    }
}

void AudioEngine::stop() {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_STOP;
    if (xQueueSend(s_audioQueue, &m, pdMS_TO_TICKS(50)) != pdPASS) {
        Serial.println("[audio] WARN: cola llena al enviar CMD_STOP");
    }
}

void AudioEngine::setVolume(uint8_t vol) {
#if DSP_VOLUME_CEILING_ENABLED
    if (vol > DSP_VOLUME_CEILING_STEP) vol = DSP_VOLUME_CEILING_STEP;
#endif
    m_targetVol.store(vol, std::memory_order_relaxed);
}

void AudioEngine::setStationTrimDb(int8_t trimDb) {
#if !DSP_STATION_TRIM_ENABLED
    (void)trimDb;
    m_stationTrimDb.store(0, std::memory_order_relaxed);
    s_trimQ15.store(32768, std::memory_order_relaxed);
    return;
#else
    if (trimDb < DSP_STATION_TRIM_MIN_DB) trimDb = DSP_STATION_TRIM_MIN_DB;
    if (trimDb > DSP_STATION_TRIM_MAX_DB) trimDb = DSP_STATION_TRIM_MAX_DB;
    m_stationTrimDb.store(trimDb, std::memory_order_relaxed);
    // 10^(dB/20) en Q15, tabla para -9..0 dB
    static const int32_t kTrimQ15[] = {11627,13045,14637,16423,18427,20675,23198,26029,29205,32768};
    s_trimQ15.store(kTrimQ15[trimDb - DSP_STATION_TRIM_MIN_DB], std::memory_order_relaxed);
    s_dspReset.store(true, std::memory_order_relaxed);
    Serial.printf("[audio] Trim de emisora: %+d dB\n", (int)trimDb);
#endif
}

void AudioEngine::handleInfoText(const char* text) {
    pushAudioLog(text);
    if (m_infoHandler) m_infoHandler(0, text);
}

uint32_t AudioEngine::bufferMin() {
    uint32_t cur = m_bufFilledCache.load(std::memory_order_relaxed);
    uint32_t v = m_bufMinCache.exchange(cur, std::memory_order_relaxed);
    return (v == 0xFFFFFFFFUL) ? cur : v;
}
uint32_t AudioEngine::dbgSamples() {
    return s_dbgSamples.load(std::memory_order_relaxed);
}
int16_t AudioEngine::dbgPcmPeak() {
    int32_t v = s_dbgPcmPeak.exchange(0, std::memory_order_relaxed);
    return (v > 32767) ? 32767 : (int16_t)v;
}
int16_t AudioEngine::dbgOutPeak() {
    int32_t v = s_dbgOutPeak.exchange(0, std::memory_order_relaxed);
    return (v > 32767) ? 32767 : (int16_t)v;
}
uint32_t AudioEngine::dbgClipCount() {
    return s_dbgClipCount.exchange(0, std::memory_order_relaxed);
}
uint8_t AudioEngine::dbgCopyLog(char out[][96], uint8_t maxItems) {
    portENTER_CRITICAL(&s_logMux);
    uint8_t n = (s_logCount < maxItems) ? s_logCount : maxItems;
    uint8_t start = (s_logHead + kLogCap - n) % kLogCap;
    for (uint8_t i = 0; i < n; ++i) {
        strncpy(out[i], s_logRing[(start + i) % kLogCap], 95);
        out[i][95] = '\0';
    }
    portEXIT_CRITICAL(&s_logMux);
    return n;
}
void AudioEngine::handleStationName(const char* name) {
    if (m_infoHandler) m_infoHandler(1, name);
}
void AudioEngine::handleStreamTitle(const char* title) {
    if (m_infoHandler) m_infoHandler(2, title);
    if (m_state.exchange(State::Playing, std::memory_order_acq_rel) != State::Playing) {
        if (m_stateHandler) m_stateHandler(State::Playing);
    }
}

void AudioEngine::setState(State st) {
    m_state.store(st, std::memory_order_release);
    if (m_stateHandler) m_stateHandler(st);
}
