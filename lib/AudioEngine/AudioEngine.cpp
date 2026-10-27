#include "AudioEngine.h"

#include <WiFi.h>

#include "../../include/config.h"

static AudioEngine* s_instance = nullptr;

AudioEngine* AudioEngine::instance() { return s_instance; }

void audio_info(const char* info) {
    if (s_instance) s_instance->handleInfoText(info);
}
void audio_showstation(const char* name) {
    if (s_instance) s_instance->handleStationName(name);
}
void audio_showstreamtitle(const char* title) {
    if (s_instance) s_instance->handleStreamTitle(title);
}
void audio_eof_stream(const char* url) {
    (void)url;
    if (s_instance) s_instance->handleStreamTitle("");
}

// ---------------------------------------------------------------------------------------
//  TAREA DE AUDIO (core 1): toda la I/O de red y decodificación corren aquí, fuera del
//  loop principal. El loop de UI nunca se bloquea con SSL / redirects / buffering.
// ---------------------------------------------------------------------------------------

enum : uint8_t {
    CMD_SET_VOLUME = 1,
    CMD_CONNECT,
    CMD_STOP
};

struct AudioMsg {
    uint8_t     cmd;
    uint8_t     vol;
    char        url[256];
};

static QueueHandle_t s_audioQueue = nullptr;

AudioEngine::AudioEngine() { s_instance = this; }

void AudioEngine::begin() {
    s_audioQueue = xQueueCreate(10, sizeof(AudioMsg));
    if (!s_audioQueue) {
        Serial.println("[audio] ERROR: queue creation failed");
        return;
    }
    m_audio.setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT);
    m_audio.forceMono(true);
    m_targetVol = DEFAULT_VOLUME;
    m_currentVol = 0;
    m_audio.setVolume(0);
    m_volCache = DEFAULT_VOLUME;
    suspendI2S();

    xTaskCreatePinnedToCore(
        AudioEngine::taskEntry, "audioplay",
        10000,                  // stack words
        this,
        2 | portPRIVILEGE_BIT,  // prioridad
        nullptr,
        0                       // core 0 (el loop de UI corre en core 1)
    );
}

void AudioEngine::loop() {
    // Mantiene comportamiento previo de API; toda la lógica vive en la tarea.
}

void AudioEngine::taskEntry(void* param) {
    static_cast<AudioEngine*>(param)->taskLoop();
}

void AudioEngine::performFadeOut() {
    if (!m_audio.isRunning() || m_currentVol == 0) {
        m_audio.setVolume(0);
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
        m_audio.setVolume(m_currentVol);
        m_audio.loop();
        vTaskDelay(pdMS_TO_TICKS(4));
        m_audio.loop();
    }
    m_audio.setVolume(0);
    m_currentVol = 0;
    // Margen para que el buffer DMA I2S drene las últimas muestras atenuadas
    vTaskDelay(pdMS_TO_TICKS(15));
}

void AudioEngine::suspendI2S() {
    if (!m_i2sStopped) {
        i2s_zero_dma_buffer((i2s_port_t)m_audio.getI2sPort());
        i2s_stop((i2s_port_t)m_audio.getI2sPort());
        pinMode(PIN_I2S_BCLK, OUTPUT);
        pinMode(PIN_I2S_LRC,  OUTPUT);
        pinMode(PIN_I2S_DOUT, OUTPUT);
        digitalWrite(PIN_I2S_BCLK, LOW);
        digitalWrite(PIN_I2S_LRC,  LOW);
        digitalWrite(PIN_I2S_DOUT, LOW);
        m_i2sStopped = true;
    }
}

void AudioEngine::resumeI2S() {
    if (m_i2sStopped) {
        i2s_start((i2s_port_t)m_audio.getI2sPort());
        i2s_zero_dma_buffer((i2s_port_t)m_audio.getI2sPort());
        m_audio.setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT);
        m_i2sStopped = false;
    } else {
        i2s_zero_dma_buffer((i2s_port_t)m_audio.getI2sPort());
    }
}

void AudioEngine::taskLoop() {
    AudioMsg msg;
    uint32_t lastReconnectAttemptMs = 0;

    for (;;) {
        // En reposo (standby / stop voluntario): esperar bloqueado portMAX_DELAY (0% CPU).
        // En modo activo pero con stream caído: esperar 100 ms para reintentar reconexión.
        // En reproducción activa: esperar 1 tick para ceder CPU y recibir comandos.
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
                        m_audio.setVolume(msg.vol);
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

                    // Fade-out suave antes de cortar el stream previo
                    performFadeOut();
                    m_audio.stopSong();
                    resumeI2S();

                    // Silencio absoluto durante la negociación SSL, cabeceras HTTP y reenganche PLL I2S
                    m_audio.setVolume(0);
                    m_currentVol = 0;
                    m_fadeInPending = true;
                    m_fadingIn = false;
                    m_warmupFrames = 0;
                    m_fadeInStartMs = millis();

                    strncpy(m_url, msg.url, sizeof(m_url) - 1);
                    m_url[sizeof(m_url) - 1] = '\0';
                    m_active = true;
                    setState(State::Connecting);
                    Serial.printf("[audio] Conectando a stream (anti-pop activo): %s\n", m_url);
                    m_audio.connecttohost(m_url);
                    m_runningCache = true;
                    lastReconnectAttemptMs = millis();
                    break;
                }

                case CMD_STOP:
                    m_active = false;
                    performFadeOut();
                    m_audio.stopSong();
                    suspendI2S();
                    m_runningCache = false;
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
            if (m_runningCache) {
                // Ejecutar hasta 6 pasadas de m_audio.loop() por cada tick de 1 ms para
                // vaciar con rapidez la ventana TCP y alimentar el decodificador sin el
                // cuello de botella de 3-6 ms entre tramas que producen los divisores cnt==3/6.
                for (int i = 0; i < 6; ++i) {
                    m_audio.loop();
                    if (!m_audio.isRunning() || uxQueueMessagesWaiting(s_audioQueue) > 0) {
                        break;
                    }
                }

                // Lógica de Fade-In suave anti-chasquido
                if (m_fadeInPending) {
                    uint32_t now = millis();
                    bool streamReady = (m_audio.getSampleRate() > 0 && m_audio.inBufferFilled() >= 8000) || (now - m_fadeInStartMs > 3500);

                    if (streamReady) {
                        m_warmupFrames++;
                        // Esperar 4 frames a volumen 0 para que reloj I2S y filtros se estabilicen
                        if (m_warmupFrames >= 4) {
                            m_fadeInPending = false;
                            m_fadingIn = true;
                            m_lastFadeStepMs = now;
                            if (m_audio.isRunning() && m_state != State::Playing) {
                                setState(State::Playing);
                            }
                        }
                    }
                } else if (m_fadingIn) {
                    uint32_t now = millis();
                    // Subir 1 paso cada 8 ms (~80 ms en total para volumen 8)
                    if (now - m_lastFadeStepMs >= 8) {
                        m_lastFadeStepMs = now;
                        if (m_currentVol < m_targetVol) {
                            m_currentVol++;
                            m_audio.setVolume(m_currentVol);
                        } else {
                            m_currentVol = m_targetVol;
                            m_audio.setVolume(m_currentVol);
                            m_fadingIn = false;
                        }
                    }
                } else if (m_currentVol != m_targetVol) {
                    m_currentVol = m_targetVol;
                    m_audio.setVolume(m_currentVol);
                }

                // refrescar caches para el loop principal
                m_runningCache   = m_audio.isRunning();
                m_rateCache      = m_audio.getSampleRate();
                m_bufFilledCache = m_audio.inBufferFilled();
                m_bufFreeCache   = m_audio.inBufferFree();
                m_volCache       = m_targetVol;

                // Si el stream se detiene de forma involuntaria (corte de red, EOF, caída de CDN)
                if (!m_runningCache) {
                    Serial.println("[audio] Stream interrumpido involuntariamente (caida de conexion/servidor)");
                    setState(State::Connecting);
                    lastReconnectAttemptMs = millis();
                }
            } else {
                // Modo activo pero stream caído: intentar auto-reconexión tras breve pausa
                m_rateCache      = 0;
                m_bufFilledCache = 0;
                m_bufFreeCache   = 0;

                uint32_t now = millis();
                if (WiFi.isConnected() && (now - lastReconnectAttemptMs >= 2000)) {
                    lastReconnectAttemptMs = now;
                    if (m_url[0] != '\0') {
                        Serial.printf("[audio] Auto-reconexion: reanudando %s\n", m_url);
                        m_audio.stopSong();
                        resumeI2S();
                        m_audio.setVolume(0);
                        m_currentVol = 0;
                        m_fadeInPending = true;
                        m_fadingIn = false;
                        m_warmupFrames = 0;
                        m_fadeInStartMs = millis();
                        m_audio.connecttohost(m_url);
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

// ---------------------------------------------------------------------------------------
//  Comandos desde el loop principal: no-bloqueantes (xQueueSend timeout=0)
// ---------------------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------------------
//  Handlers de eventos (llamados desde la tarea de audio)
// ---------------------------------------------------------------------------------------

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