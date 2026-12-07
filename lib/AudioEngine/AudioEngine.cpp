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
    CMD_SET_VOLUME = 1,
    CMD_CONNECT,
    CMD_STOP,
    CMD_BEEP,
    CMD_SET_TONE
};

struct AudioMsg {
    uint8_t cmd;
    uint8_t vol;
    int8_t  toneLow;
    int8_t  toneMid;
    int8_t  toneHigh;
    char    url[256];
};

static QueueHandle_t s_audioQueue = nullptr;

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
    m_audio->setVolumeSteps(VOLUME_STEPS);
    m_targetVol = DEFAULT_VOLUME;
    m_currentVol = 0;
    m_audio->setVolume(0, 1);
    m_volCache = DEFAULT_VOLUME;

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

    for (;;) {
        TickType_t waitTicks = portMAX_DELAY;
        if (m_active) {
            waitTicks = m_runningCache ? 1 : pdMS_TO_TICKS(100);
        }

        if (xQueueReceive(s_audioQueue, &msg, waitTicks) == pdPASS) {
            switch (msg.cmd) {
                case CMD_SET_VOLUME:
                    m_targetVol = msg.vol;
                    m_volCache = msg.vol;
                    if (!m_fadeInPending && !m_fadingIn) {
                        m_currentVol = msg.vol;
                        m_audio->setVolume(msg.vol, 1);
                    }
                    break;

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
                    m_runningCache = true;
                    lastReconnectAttemptMs = millis();
                    break;
                }

                case CMD_STOP:
                    m_active = false;
                    performFadeOut();
                    m_audio->stopSong();
                    m_runningCache = false;
                    m_fadeInPending = false;
                    m_fadingIn = false;
                    m_currentVol = 0;
                    setState(State::Stopped);
                    break;

                case CMD_BEEP:
                    // En ESP32-audioI2S 3.4.4 el canal i2s_std es interno; el aviso se muestra en OLED.
                    break;

                case CMD_SET_TONE:
                    m_audio->setTone((float)msg.toneLow, (float)msg.toneMid, (float)msg.toneHigh);
                    Serial.printf("[audio] EQ aplicado: graves=%+d dB, medios=%+d dB, agudos=%+d dB\n",
                                  (int)msg.toneLow, (int)msg.toneMid, (int)msg.toneHigh);
                    break;

                default:
                    break;
            }
        }

        if (m_active) {
            if (m_runningCache) {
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

                // Lógica de Fade-In suave anti-chasquido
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
                            if (m_audio->isRunning() && m_state != State::Playing) {
                                setState(State::Playing);
                            }
                        }
                    }
                } else if (m_fadingIn) {
                    uint32_t now = millis();
                    if (now - m_lastFadeStepMs >= 8) {
                        m_lastFadeStepMs = now;
                        if (m_currentVol < m_targetVol) {
                            m_currentVol++;
                            m_audio->setVolume(m_currentVol, 1);
                        } else {
                            m_currentVol = m_targetVol;
                            m_audio->setVolume(m_currentVol, 1);
                            m_fadingIn = false;
                        }
                    }
                } else if (m_currentVol != m_targetVol) {
                    m_currentVol = m_targetVol;
                    m_audio->setVolume(m_currentVol, 1);
                }

                m_runningCache   = m_audio->isRunning();
                m_rateCache      = m_audio->getSampleRate();
                m_bufFilledCache = m_audio->inBufferFilled();
                m_bufFreeCache   = m_audio->inBufferFree();
                m_volCache       = m_targetVol;

                if (!m_runningCache) {
                    Serial.println("[audio] Stream interrumpido involuntariamente (caida de conexion/servidor)");
                    setState(State::Connecting);
                    lastReconnectAttemptMs = millis();
                }
            } else {
                m_rateCache      = 0;
                m_bufFilledCache = 0;
                m_bufFreeCache   = 0;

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
                        m_runningCache = true;
                    }
                }
            }
        } else {
            m_rateCache      = 0;
            m_bufFilledCache = 0;
            m_bufFreeCache   = 0;
        }
    }
}

void AudioEngine::play(const char* url) {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_CONNECT;
    if (url) strncpy(m.url, url, sizeof(m.url) - 1);
    m.url[sizeof(m.url) - 1] = '\0';
    xQueueSend(s_audioQueue, &m, 0);
}

void AudioEngine::stop() {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_STOP;
    xQueueSend(s_audioQueue, &m, 0);
}

void AudioEngine::setVolume(uint8_t vol) {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_SET_VOLUME;
    m.vol = vol;
    xQueueSend(s_audioQueue, &m, 0);
    m_volCache = vol;
}

void AudioEngine::setTone(int8_t low, int8_t mid, int8_t high) {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_SET_TONE;
    m.toneLow = low;
    m.toneMid = mid;
    m.toneHigh = high;
    xQueueSend(s_audioQueue, &m, 0);
}

void AudioEngine::beepConfirm() {
    if (!s_audioQueue) return;
    AudioMsg m = {};
    m.cmd = CMD_BEEP;
    xQueueSend(s_audioQueue, &m, 0);
}

void AudioEngine::handleInfoText(const char* text) {
    if (m_infoHandler) m_infoHandler(0, text);
}
void AudioEngine::handleStationName(const char* name) {
    if (m_infoHandler) m_infoHandler(1, name);
}
void AudioEngine::handleStreamTitle(const char* title) {
    if (m_infoHandler) m_infoHandler(2, title);
    if (m_state != State::Playing) {
        m_state = State::Playing;
        if (m_stateHandler) m_stateHandler(m_state);
    }
}

void AudioEngine::setState(State st) {
    m_state = st;
    if (m_stateHandler) m_stateHandler(st);
}
