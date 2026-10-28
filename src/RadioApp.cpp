#include "RadioApp.h"

#include <WiFi.h>
#include <ArduinoOTA.h>
#include <time.h>

#include "config.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

void RadioApp::setup() {
    // Desactivar detector de brownout hardware para evitar reinicios por microcaídas
    // transitorias en riel de 3.3V mientras se usa montaje en protoboard con jumpers
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

    // Sincronización horaria automática vía NTP (CET/CEST para España)
    configTzTime(NTP_TIMEZONE, NTP_SERVER1, NTP_SERVER2);

    m_config.begin();

    m_audio.begin();
    m_audio.setStateHandler([this](AudioEngine::State st) { onAudioEvent(st); });
    m_audio.setInfoHandler([this](uint8_t ev, const char* msg) { onAudioInfo(ev, msg); });

    m_input.begin();
    m_weather.begin();

    // OLED SH1106: iniciar en modo Standby con contraste atenuado por seguridad ante cortes de luz
    m_display.begin();
    m_display.setWifi(false);
    uint8_t initSt = m_config.station();
    if (initSt >= STATION_COUNT) initSt = 0;
    m_display.setStationInfo(initSt, STATION_COUNT, STATIONS[initSt].name);
    m_display.showStandby();

    syncVolume();

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_POWER_17dBm);
    connectBestWifi();
}

void RadioApp::connectBestWifi() {
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

    Serial.printf("[wifi] Escaneando nodos de '%s' para elegir mejor BSSID...\n", WIFI_SSID);
    int n = WiFi.scanNetworks(false, false, false, 220);
    int bestIdx = -1;
    int bestRssi = -1000;
    uint8_t bestBssid[6] = {0};
    int32_t bestCh = 0;

    for (int i = 0; i < n; ++i) {
        if (WiFi.SSID(i) == WIFI_SSID) {
            int rssi = WiFi.RSSI(i);
            const uint8_t* bssid = WiFi.BSSID(i);
            int32_t ch = WiFi.channel(i);
            if (bssid) {
                Serial.printf("[wifi]   candidato %d: BSSID=%02X:%02X:%02X:%02X:%02X:%02X ch=%d rssi=%d dBm\n",
                              i, bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], (int)ch, rssi);
                if (rssi > bestRssi) {
                    bestRssi = rssi;
                    bestIdx = i;
                    bestCh = ch;
                    memcpy(bestBssid, bssid, 6);
                }
            }
        }
    }
    WiFi.scanDelete();

    if (bestIdx >= 0) {
        Serial.printf("[wifi] Conectando fijando mejor BSSID=%02X:%02X:%02X:%02X:%02X:%02X ch=%d (%d dBm)\n",
                      bestBssid[0], bestBssid[1], bestBssid[2], bestBssid[3], bestBssid[4], bestBssid[5],
                      (int)bestCh, bestRssi);
        WiFi.begin(WIFI_SSID, WIFI_PASS, bestCh, bestBssid, true);
    } else {
        Serial.println("[wifi] No se encontro BSSID especifico en escaneo rapido, usando WiFi.begin general");
        WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    m_lastWifiAttemptMs = millis();
}

void RadioApp::roamIfBetterAp() {
    if (!WiFi.isConnected()) return;
    int curRssi = WiFi.RSSI();
    uint8_t* curBssidPtr = WiFi.BSSID();
    uint8_t curBssid[6] = {0};
    if (curBssidPtr) memcpy(curBssid, curBssidPtr, 6);
    int32_t curCh = WiFi.channel();

    // Escaneo rápido primero en el canal actual (~200 ms) donde operan los nodos Mesh
    int n = WiFi.scanNetworks(false, false, false, 200, curCh > 0 ? curCh : 0);
    int bestIdx = -1;
    int bestRssi = curRssi;
    uint8_t bestBssid[6] = {0};
    int32_t bestCh = curCh;

    for (int i = 0; i < n; ++i) {
        if (WiFi.SSID(i) == WIFI_SSID) {
            int rssi = WiFi.RSSI(i);
            const uint8_t* bssid = WiFi.BSSID(i);
            if (bssid && memcmp(bssid, curBssid, 6) != 0 && rssi > bestRssi) {
                bestRssi = rssi;
                bestIdx = i;
                bestCh = WiFi.channel(i);
                memcpy(bestBssid, bssid, 6);
            }
        }
    }
    WiFi.scanDelete();

    // Cambiar de nodo solo si hay otro AP del mismo SSID con al menos +10 dB más de señal
    if (bestIdx >= 0 && (bestRssi - curRssi >= 10)) {
        Serial.printf("[wifi] Roaming activo: cambiando de %d dBm a mejor AP %02X:%02X:%02X:%02X:%02X:%02X ch=%d (%d dBm)\n",
                      curRssi, bestBssid[0], bestBssid[1], bestBssid[2], bestBssid[3], bestBssid[4], bestBssid[5],
                      (int)bestCh, bestRssi);
        WiFi.disconnect();
        delay(20);
        WiFi.begin(WIFI_SSID, WIFI_PASS, bestCh, bestBssid, true);
        m_lastWifiAttemptMs = millis();
        if (!m_standby) {
            playStation(m_config.station());
        }
    }
}

void RadioApp::loop() {
    if (WiFi.isConnected()) {
        ArduinoOTA.handle();
    }

    if (m_otaInProgress) {
        // En proceso de actualización OTA: ceder CPU sin retardos para maximizar tasa de transferencia
        yield();
        return;
    }

    m_input.update();
    m_audio.loop();
    m_config.update();
    if (m_standby || (m_audio.state() == AudioEngine::State::Playing && m_audio.bufferFilled() > 60000)) {
        m_weather.update(millis());
    }

    bool wifiOk = WiFi.isConnected();
    m_display.setWifi(wifiOk);
    m_display.setWeather(m_weather.hasValidData(millis()), m_weather.temperature(), (uint8_t)m_weather.condition());
    m_display.setWeatherYecla(m_weather.hasValidDataYecla(millis()), m_weather.temperatureYecla(), (uint8_t)m_weather.conditionYecla());
    if (m_weather.sunriseMinute() > 0 && m_weather.sunsetMinute() > 0) {
        m_display.setSunTimes(m_weather.sunriseMinute(), m_weather.sunsetMinute(),
                              m_weather.sunriseMinuteYecla(), m_weather.sunsetMinuteYecla());
    }

    if (!wifiOk) {
        if (millis() - m_lastWifiAttemptMs >= 10000) {
            m_lastWifiAttemptMs = millis();
            Serial.println("[wifi] Conexion WiFi perdida o pendiente... buscando mejor AP");
            WiFi.disconnect();
            delay(50);
            connectBestWifi();
        }
    } else if (wifiOk && !m_wifiWasConnected) {
        m_wifiWasConnected = true;
        Serial.printf("[boot] wifi connected (IP: %s, BSSID: %s, RSSI: %d dBm), iniciando OTA y servicios\n",
                      WiFi.localIP().toString().c_str(),
                      WiFi.BSSIDstr().c_str(),
                      (int)WiFi.RSSI());
        m_display.setWifi(true);
        setupOta();
        if (m_standby) {
            Serial.println("[boot] Inicio en STANDBY: audio apagado, solicitando clima");
            m_weather.forceUpdate();
        } else {
            playStation(m_config.station());
        }
    }

    if (millis() - m_lastBeatMs >= 5000) {
        m_lastBeatMs = millis();
        struct tm ti;
        char timeStr[16] = "--:--:--";
        if (getLocalTime(&ti, 0)) {
            snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
        }
        int curRssi = wifiOk ? (int)WiFi.RSSI() : 0;
        Serial.printf("[beat] %lu wifi=%s(%d,%s) ip=%s time=%s st=%d buf=%d run=%d vol=%u heap=%u minheap=%u psram=%u srate=%u samp=%lu peak=%d/%d last=\"%s\"\n",
                      (unsigned long)m_lastBeatMs,
                      wifiOk ? "OK" : "NO",
                      curRssi,
                      wifiOk ? WiFi.BSSIDstr().c_str() : "-",
                      wifiOk ? WiFi.localIP().toString().c_str() : "-",
                      timeStr,
                      (int)m_audio.state(), m_audio.bufferFilled(),
                      m_audio.isRunning() ? 1 : 0, m_audio.volume(),
                      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                      (unsigned)ESP.getFreePsram(), (unsigned)m_audio.sampleRate(),
                      (unsigned long)m_audio.dbgSamples(), (int)m_audio.dbgPcmPeak(), (int)m_audio.dbgOutPeak(),
                      m_lastAudioInfo);

        // Vigilancia de roaming: si la señal cae por debajo de -63 dBm de forma sostenida
        // (p. ej. asociado al nodo Mesh lejano en lugar del cercano de -40 dBm), buscar mejor AP
        if (wifiOk && curRssi < -63) {
            if (m_weakWifiCount < 255) m_weakWifiCount++;
            uint8_t threshold = (m_standby || m_audio.bufferFilled() < 15000) ? 2 : 6;
            if (m_weakWifiCount >= threshold && (millis() - m_lastRoamScanMs >= 60000 || m_lastRoamScanMs == 0)) {
                m_lastRoamScanMs = millis();
                m_weakWifiCount = 0;
                roamIfBetterAp();
            }
        } else {
            m_weakWifiCount = 0;
        }
    }

    InputController::Event ev;
    while ((ev = m_input.poll()) != InputController::Event::None) {
        onInputEvent(ev);
    }

    while (Serial.available() > 0) {
        handleSerialCmd((char)Serial.read());
    }

    m_display.update(millis());
}

void RadioApp::setupOta() {
    if (m_otaStarted) return;
    m_otaStarted = true;

    ArduinoOTA.setHostname(OTA_HOSTNAME);
    ArduinoOTA.setPort(OTA_PORT);

    ArduinoOTA.onStart([this]() {
        m_otaInProgress = true;
        String type = (ArduinoOTA.getCommand() == U_FLASH) ? "firmware" : "filesystem";
        Serial.printf("[ota] Inicio de actualizacion: %s\n", type.c_str());

        // Suspender el motor de audio de inmediato para no consumir CPU ni ancho de banda
        m_audio.stop();
        delay(100);

        m_display.showOtaProgress(0, 100);
    });

    ArduinoOTA.onEnd([this]() {
        Serial.println("\n[ota] Actualizacion finalizada con exito. Reiniciando...");
        m_display.showOtaSuccess();
    });

    ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
        static unsigned int lastPct = 999;
        unsigned int pct = (total > 0) ? ((progress * 100) / total) : 0;
        if (pct != lastPct && (pct % 10 == 0 || pct == 100)) {
            lastPct = pct;
            Serial.printf("[ota] Progreso: %u%%\n", pct);
            m_display.showOtaProgress(progress, total);
        }
    });

    ArduinoOTA.onError([this](ota_error_t error) {
        m_otaInProgress = false;
        Serial.printf("[ota] Error [%u]: ", error);
        const char* msg = "Error";
        if (error == OTA_AUTH_ERROR) msg = "Auth Failed";
        else if (error == OTA_BEGIN_ERROR) msg = "Begin Failed";
        else if (error == OTA_CONNECT_ERROR) msg = "Connect Failed";
        else if (error == OTA_RECEIVE_ERROR) msg = "Receive Failed";
        else if (error == OTA_END_ERROR) msg = "End Failed";
        Serial.println(msg);
        m_display.showOtaError(msg);
    });

    ArduinoOTA.begin();
    Serial.printf("[ota] Servidor OTA activo en %s.local:%u (IP: %s)\n",
                  OTA_HOSTNAME, OTA_PORT, WiFi.localIP().toString().c_str());
}

void RadioApp::onInputEvent(InputController::Event ev) {
    if (m_standby) {
        Serial.printf("[app] Despertando de standby via evento: %d\n", (int)ev);
        m_standby = false;
        m_display.wake();
        if (ev == InputController::Event::NextStation) {
            changeStation(1);
        } else if (ev == InputController::Event::PrevStation) {
            changeStation(-1);
        } else if (ev >= InputController::Event::PresetRecall1 && ev <= InputController::Event::PresetRecall5) {
            uint8_t id = (uint8_t)ev - (uint8_t)InputController::Event::PresetRecall1;
            recallPreset(id);
        } else {
            playStation(m_config.station());
        }
        return;
    }

    switch (ev) {
        case InputController::Event::VolUp:
            if (m_config.volume() < VOLUME_STEPS) {
                m_config.setVolume(m_config.volume() + 1);
                syncVolume();
                m_display.showVolume(m_config.volume());
            }
            break;

        case InputController::Event::VolDown:
            if (m_config.volume() > 0) {
                m_config.setVolume(m_config.volume() - 1);
                syncVolume();
                m_display.showVolume(m_config.volume());
            }
            break;

        case InputController::Event::EncoderClick:
            Serial.println("[app] Entrando en standby (reloj, clima, audio en pausa)");
            m_standby = true;
            m_weather.forceUpdate();
            m_display.showStandby();
            m_audio.stop();
            break;

        case InputController::Event::PrevStation:
            changeStation(-1);
            break;

        case InputController::Event::NextStation:
            changeStation(1);
            break;

        case InputController::Event::PresetRecall1:
        case InputController::Event::PresetRecall2:
        case InputController::Event::PresetRecall3:
        case InputController::Event::PresetRecall4:
        case InputController::Event::PresetRecall5: {
            uint8_t id = (uint8_t)ev - (uint8_t)InputController::Event::PresetRecall1;
            recallPreset(id);
            break;
        }

        case InputController::Event::PresetSave1:
        case InputController::Event::PresetSave2:
        case InputController::Event::PresetSave3:
        case InputController::Event::PresetSave4:
        case InputController::Event::PresetSave5: {
            uint8_t id = (uint8_t)ev - (uint8_t)InputController::Event::PresetSave1;
            savePreset(id);
            break;
        }

        default:
            break;
    }
}

void RadioApp::onAudioEvent(AudioEngine::State st) {
    if (st == AudioEngine::State::Playing) {
        m_display.setBufferPercent(100);
    }
}

void RadioApp::onAudioInfo(uint8_t ev, const char* msg) {
    (void)ev;
    if (msg) {
        strncpy(m_lastAudioInfo, msg, sizeof(m_lastAudioInfo) - 1);
        m_lastAudioInfo[sizeof(m_lastAudioInfo) - 1] = '\0';
        Serial.printf("[audio] %s\n", msg);
    }
}

void RadioApp::handleSerialCmd(char c) {
    if (c == '+') {
        onInputEvent(InputController::Event::VolUp);
    } else if (c == '-') {
        onInputEvent(InputController::Event::VolDown);
    } else if (c == 'n' || c == 'N') {
        onInputEvent(InputController::Event::NextStation);
    } else if (c == 'p' || c == 'P') {
        onInputEvent(InputController::Event::PrevStation);
    } else if (c >= '1' && c <= '5') {
        uint8_t id = (uint8_t)(c - '1');
        onInputEvent((InputController::Event)((uint8_t)InputController::Event::PresetRecall1 + id));
    } else if (c == 's' || c == 'S') {
        m_standby = !m_standby;
        Serial.printf("[cmd] standby=%d\n", m_standby ? 1 : 0);
        if (m_standby) {
            m_weather.forceUpdate();
            m_display.showStandby();
            m_audio.stop();
        } else {
            m_display.wake();
            playStation(m_config.station());
        }
    }
}

void RadioApp::changeStation(int8_t delta) {
    int16_t nxt = (int16_t)m_config.station() + delta;
    if (nxt < 0) nxt = STATION_COUNT - 1;
    if (nxt >= STATION_COUNT) nxt = 0;
    playStation((uint8_t)nxt);
}

void RadioApp::playStation(uint8_t idx) {
    if (idx >= STATION_COUNT) return;

    const Station& st = STATIONS[idx];
    m_config.setStation(idx);

    m_display.renderStation(idx, STATION_COUNT_MAX, st.name);
    m_display.setBufferPercent(0);

    m_audio.play(st.url);
}

void RadioApp::savePreset(uint8_t id) {
    if (id >= PRESET_COUNT) return;
    uint8_t curSt = m_config.station();
    if (curSt >= STATION_COUNT) curSt = 0;
    m_config.setPreset(id, curSt);
    m_config.save();
    m_display.showPresetSaved(id + 1, STATIONS[curSt].name);
    m_audio.beepConfirm();
    Serial.printf("[preset] Memorizado Preset %u -> emisora %u (%s)\n",
                  (unsigned)(id + 1), (unsigned)curSt, STATIONS[curSt].name);
}

void RadioApp::recallPreset(uint8_t id) {
    if (id >= PRESET_COUNT) return;
    uint8_t stIdx = m_config.preset(id);
    if (stIdx >= STATION_COUNT) stIdx = 0;
    Serial.printf("[preset] Cargando Preset %u -> emisora %u (%s)\n",
                  (unsigned)(id + 1), (unsigned)stIdx, STATIONS[stIdx].name);
    playStation(stIdx);
}

void RadioApp::syncVolume() {
    uint8_t vol = m_config.volume();
    m_audio.setVolume(vol);
}
