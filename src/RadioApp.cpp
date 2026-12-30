#include "RadioApp.h"

#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <time.h>

#include "config.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

void RadioApp::setup() {
    m_bootMs = millis();
    m_wifiDisconnectedSinceMs = m_bootMs;

    // Desactivar detector de brownout hardware para evitar reinicios por microcaídas
    // transitorias en riel de 3.3V mientras se usa montaje en protoboard con jumpers
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

    // Sincronización horaria automática vía NTP (CET/CEST para España)
    configTzTime(NTP_TIMEZONE, NTP_SERVER1, NTP_SERVER2);

    m_config.begin();
    // Comprobar si un firmware recién actualizado ha fallado en arranques previos -> rollback
    m_remoteOta.checkBootRollback(m_config);

    // Cargar emisoras (inyectando emisoras privadas desde NVS/secrets.h) y contenido diario desde LittleFS
    stationsClearPrivate();
    stationsAddPrivate(m_config.privateStationName(), m_config.privateStationUrl(),
                       m_config.privateStationTrimDb(), m_config.privateStationQr());
    stationsAddPrivate(m_config.privateStation2Name(), m_config.privateStation2Url(),
                       m_config.privateStation2TrimDb(), m_config.privateStation2Qr());
    stationsBegin();
    m_daily.begin();

    // Migración automática única de presets guardados por índice -> URL
    bool migratedPresets = false;
    for (uint8_t i = 0; i < PRESET_COUNT; ++i) {
        if (strlen(m_config.presetUrl(i)) == 0) {
            uint8_t legacyIdx = m_config.preset(i);
            if (legacyIdx < stationsCount()) {
                m_config.setPresetUrl(i, stationGet(legacyIdx).url);
                migratedPresets = true;
            }
        }
    }
    if (migratedPresets) {
        m_config.save();
        Serial.println("[preset] Presets existentes migrados a identificacion por URL");
    }

    m_audio.begin();
    m_audio.setStateHandler([this](AudioEngine::State st) { onAudioEvent(st); });
    m_audio.setInfoHandler([this](uint8_t ev, const char* msg) { onAudioInfo(ev, msg); });

    m_input.begin();
    m_weather.begin();

    // OLED SH1106: iniciar en modo Standby con contraste atenuado por seguridad ante cortes de luz
    m_display.begin();
    m_display.setDailyContent(&m_daily);
    m_display.setWifi(false);
    uint8_t initSt = m_config.station();
    const char* savedStUrl = m_config.stationUrl();
    if (savedStUrl && strlen(savedStUrl) > 0) {
        int8_t found = stationsFindByUrl(savedStUrl);
        initSt = (found >= 0) ? (uint8_t)found : 0;
    }
    if (initSt >= stationsCount()) initSt = 0;
    if (initSt != m_config.station()) {
        m_config.setStation(initSt);
    }
    m_display.setStationInfo(initSt, stationsCount(), stationGet(initSt).name, stationGet(initSt).qrUrl);
    m_display.showStandby();

    syncVolume();

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_POWER_17dBm);
    connectBestWifi();

    setupWebPortal();
}

void RadioApp::connectBestWifi() {
    struct WifiCred {
        const char* ssid;
        const char* pass;
    };
    WifiCred creds[2];
    uint8_t credCount = 0;

    auto isValidSsid = [](const char* s) -> bool {
        return s && strlen(s) > 0 && strcmp(s, "TU_RED_WIFI") != 0 && strcmp(s, "TU_SEGUNDA_RED_WIFI") != 0;
    };

    const char* ssid1 = m_config.wifiSsid();
    const char* pass1 = m_config.wifiPass();
    if (isValidSsid(ssid1)) {
        creds[credCount++] = { ssid1, pass1 };
    }
    const char* ssid2 = m_config.wifiSsid2();
    const char* pass2 = m_config.wifiPass2();
    if (isValidSsid(ssid2) && (credCount == 0 || strcmp(ssid2, creds[0].ssid) != 0)) {
        creds[credCount++] = { ssid2, pass2 };
    }

    if (credCount == 0) {
        Serial.println("[wifi] Sin credenciales WiFi configuradas; abriendo portal de rescate");
        m_lastWifiAttemptMs = millis();
        enterRescueAp(false);
        return;
    }

    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

    if (credCount == 1) {
        Serial.printf("[wifi] Escaneando nodos de '%s' para elegir mejor BSSID...\n", creds[0].ssid);
    } else {
        Serial.printf("[wifi] Escaneando redes conocidas ('%s', '%s') para elegir mejor BSSID...\n",
                      creds[0].ssid, creds[1].ssid);
    }

    int n = WiFi.scanNetworks(false, false, false, 220);
    int bestIdx = -1;
    int bestCred = -1;
    int bestRssi = -1000;
    uint8_t bestBssid[6] = {0};
    int32_t bestCh = 0;

    for (int i = 0; i < n; ++i) {
        String foundSsid = WiFi.SSID(i);
        int matchedCred = -1;
        for (uint8_t c = 0; c < credCount; ++c) {
            if (foundSsid == creds[c].ssid) {
                matchedCred = (int)c;
                break;
            }
        }
        if (matchedCred >= 0) {
            int rssi = WiFi.RSSI(i);
            const uint8_t* bssid = WiFi.BSSID(i);
            int32_t ch = WiFi.channel(i);
            if (bssid) {
                Serial.printf("[wifi]   candidato %d (%s): BSSID=%02X:%02X:%02X:%02X:%02X:%02X ch=%d rssi=%d dBm\n",
                              i, creds[matchedCred].ssid,
                              bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], (int)ch, rssi);
                if (rssi > bestRssi) {
                    bestRssi = rssi;
                    bestIdx = i;
                    bestCred = matchedCred;
                    bestCh = ch;
                    memcpy(bestBssid, bssid, 6);
                }
            }
        }
    }
    WiFi.scanDelete();

    if (bestIdx >= 0 && bestCred >= 0) {
        Serial.printf("[wifi] Conectando a '%s' fijando mejor BSSID=%02X:%02X:%02X:%02X:%02X:%02X ch=%d (%d dBm)\n",
                      creds[bestCred].ssid,
                      bestBssid[0], bestBssid[1], bestBssid[2], bestBssid[3], bestBssid[4], bestBssid[5],
                      (int)bestCh, bestRssi);
        WiFi.begin(creds[bestCred].ssid, creds[bestCred].pass, bestCh, bestBssid, true);
    } else {
        uint8_t idx = m_wifiFallbackIdx % credCount;
        m_wifiFallbackIdx = (idx + 1) % credCount;
        Serial.printf("[wifi] No se encontro BSSID especifico en escaneo rapido, usando WiFi.begin('%s')\n",
                      creds[idx].ssid);
        WiFi.begin(creds[idx].ssid, creds[idx].pass);
    }
    m_lastWifiAttemptMs = millis();
}

void RadioApp::roamIfBetterAp() {
    if (!WiFi.isConnected() || m_webPortal.isRescueApActive()) return;
    String curSsid = WiFi.SSID();
    const char* ssid = nullptr;
    const char* pass = nullptr;
    if (curSsid == m_config.wifiSsid()) {
        ssid = m_config.wifiSsid();
        pass = m_config.wifiPass();
    } else if (m_config.hasWifi2() && curSsid == m_config.wifiSsid2()) {
        ssid = m_config.wifiSsid2();
        pass = m_config.wifiPass2();
    } else {
        return;
    }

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
        if (WiFi.SSID(i) == ssid) {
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
        WiFi.begin(ssid, pass, bestCh, bestBssid, true);
        m_lastWifiAttemptMs = millis();
        if (!m_standby) {
            playStation(m_config.station());
        }
    }
}

void RadioApp::setupWebPortal() {
    WebPortal::Callbacks cbs;
    cbs.onRequestOtaCheck = [this]() {
        m_pendingOtaCheck = true;
    };
    cbs.onRequestStationsSync = [this]() {
        m_pendingStationsSync = true;
    };
    cbs.getSampleRate = [this]() -> uint32_t {
        return m_audio.sampleRate();
    };
    cbs.getAudioDiag = [this](WebPortal::AudioDiag& d) {
        d.bufFilled  = m_audio.bufferFilled();
        d.bufFree    = m_audio.bufferFree();
        d.bufMin     = m_audio.bufferMin();
        d.bitRate    = m_audio.bitRate();
        d.channels   = m_audio.channels();
        d.bps        = m_audio.bitsPerSample();
        d.codec      = m_audio.codecName();
        d.dspSamples = m_audio.dbgSamples();
        d.pcmPeak    = m_audio.dbgPcmPeak();
        d.outPeak    = m_audio.dbgOutPeak();
        d.clipCount  = m_audio.dbgClipCount();
        d.volume     = m_audio.volume();
#if DSP_STATION_TRIM_ENABLED
        d.trimDb     = stationGet(m_config.station()).trimDb;
#else
        d.trimDb     = 0;
#endif
        d.logCount   = m_audio.dbgCopyLog(d.log, 10);
    };
    cbs.onWebOtaStart = [this]() {
        m_otaInProgress = true;
        m_audio.stop();
        delay(80);
        m_display.showOtaProgress(0, 100);
    };
    cbs.onWebOtaProgress = [this](unsigned int done, unsigned int total) {
        m_display.showOtaProgress(done, total);
    };
    cbs.onWebOtaSuccess = [this]() {
        m_display.showOtaSuccess();
    };
    cbs.onWebOtaError = [this](const char* err) {
        m_otaInProgress = false;
        m_display.showOtaError(err);
    };
    cbs.getCurrentStationName = [this]() -> const char* {
        return stationGet(m_config.station()).name;
    };
    cbs.getLastOtaStatus = [this]() -> const char* {
        return m_remoteOta.lastStatus();
    };
    m_webPortal.begin(&m_config, cbs);
}

void RadioApp::enterRescueAp(bool manual) {
    m_manualRescueAp = manual;
    m_audio.stop();
    m_standby = true;
    m_webPortal.startRescueAp();
    m_display.showRescueAp(RESCUE_AP_SSID, WiFi.softAPIP().toString().c_str());
}

void RadioApp::exitRescueAp() {
    m_manualRescueAp = false;
    m_webPortal.stopRescueAp();
    m_display.showStandby();
    if (!WiFi.isConnected()) {
        connectBestWifi();
    }
}

void RadioApp::runRemoteStationsSync(bool showUi) {
    if (!WiFi.isConnected()) return;
    if (showUi) {
        m_display.showStatusMessage("EMISORAS", "Actualizando lista...", "GitHub");
    }

    String prevUrl;
    if (stationsCount() > 0) {
        prevUrl = stationGet(m_config.station()).url;
    } else if (strlen(m_config.stationUrl()) > 0) {
        prevUrl = m_config.stationUrl();
    }

    m_lastStationsSyncMs = millis();
    bool changed = false;
    bool ok = stationsSyncRemote(REMOTE_STATIONS_URL, &changed);
    bool currentDisappeared = false;
    if (ok) {
        uint8_t cur = m_config.station();
        if (prevUrl.length() > 0) {
            int8_t found = stationsFindByUrl(prevUrl.c_str());
            if (found >= 0) {
                cur = (uint8_t)found;
            } else {
                cur = 0;
                currentDisappeared = true;
            }
        }
        if (cur >= stationsCount()) cur = 0;
        m_config.setStation(cur);
        m_config.setStationUrl(stationGet(cur).url);
        m_display.setStationInfo(cur, stationsCount(), stationGet(cur).name, stationGet(cur).qrUrl);
        if (!m_standby && changed && currentDisappeared) {
            playStation(cur);
        }
    }

    if (showUi) {
        if (ok) {
            m_display.showStatusMessage("EMISORAS", changed ? "Lista actualizada" : "Sin cambios");
        } else {
            m_display.showStatusMessage("EMISORAS", "Error de red");
        }
        delay(1200);
        if (m_standby) m_display.showStandby();
        else {
            const Station& st = stationGet(m_config.station());
            m_display.renderStation(m_config.station(), stationsCount(), st.name, st.qrUrl);
        }
    }
}

void RadioApp::runRemoteDailySync() {
    if (!WiFi.isConnected()) return;
    const char* url = m_config.dailyUrl();
    const char* tok = m_config.dailyToken();
    if (!url || strlen(url) < 8) return;
    m_lastDailySyncMs = millis();
    bool changed = false;
    if (m_daily.syncRemote(url, tok, &changed) && changed) {
        m_display.markDirty();
    }
}

void RadioApp::runRemoteOtaCheck(bool force, bool showUi) {
    if (!WiFi.isConnected()) return;
    if (showUi) {
        m_display.showStatusMessage("ACTUALIZACION", "Buscando en GitHub...", "v" FW_VERSION);
    }

    RemoteOta::Result res = m_remoteOta.checkAndUpdate(
        m_config,
        REMOTE_OTA_MANIFEST_URL,
        force,
        [this](const char* newVer) {
            m_otaInProgress = true;
            m_audio.stop();
            delay(100);
            Serial.printf("[ota] Iniciando descarga v%s\n", newVer ? newVer : "?");
            m_display.showOtaProgress(0, 100);
        },
        [this](unsigned int done, unsigned int total) {
            m_display.showOtaProgress(done, total);
        },
        [this]() {
            m_display.showOtaSuccess();
        },
        [this](const char* err) {
            m_otaInProgress = false;
            m_display.showOtaError(err);
            delay(2000);
        }
    );

    m_otaInProgress = false;

    if (showUi && res != RemoteOta::Result::Updated) {
        const char* line1 = (res == RemoteOta::Result::UpToDate) ? "Ya esta al dia" : m_remoteOta.lastStatus();
        m_display.showStatusMessage("OTA GITHUB", line1, "v" FW_VERSION);
        delay(1500);
        if (m_standby) m_display.showStandby();
        else {
            const Station& st = stationGet(m_config.station());
            m_display.renderStation(m_config.station(), stationsCount(), st.name, st.qrUrl);
        }
    }
}

void RadioApp::loop() {
    m_webPortal.loop();

    if (WiFi.isConnected()) {
        ArduinoOTA.handle();
    }

    if (m_otaInProgress || m_webPortal.isUploadInProgress()) {
        // En proceso de actualización OTA: ceder CPU sin retardos para maximizar tasa de transferencia
        yield();
        return;
    }

    // Procesar acciones solicitadas desde el portal web local
    if (m_pendingStationsSync) {
        m_pendingStationsSync = false;
        runRemoteStationsSync(true);
    }
    if (m_pendingOtaCheck) {
        m_pendingOtaCheck = false;
        runRemoteOtaCheck(false, true);
    }

    m_input.update();
    m_audio.loop();
    m_config.update();
    if (!m_webPortal.isRescueApActive() &&
        (m_standby || (m_audio.state() == AudioEngine::State::Playing && m_audio.bufferFilled() > 60000))) {
        m_weather.update(millis());
    }

    uint32_t now = millis();
    bool wifiOk = WiFi.isConnected();
    m_display.setWifi(wifiOk);
    m_display.setWeather(m_weather.hasValidData(now), m_weather.temperature(),
                         (uint8_t)m_weather.condition(), m_weather.isDay());
    m_display.setWeatherYecla(m_weather.hasValidDataYecla(now), m_weather.temperatureYecla(),
                              (uint8_t)m_weather.conditionYecla(), m_weather.isDayYecla());
    if (m_weather.sunriseMinute() > 0 && m_weather.sunsetMinute() > 0) {
        m_display.setSunTimes(m_weather.sunriseMinute(), m_weather.sunsetMinute(),
                              m_weather.sunriseMinuteYecla(), m_weather.sunsetMinuteYecla());
    }

    // Drenar eventos de audio (Core 0 -> Core 1) de forma thread-safe
    {
        bool hasState = false;
        AudioEngine::State st = AudioEngine::State::Stopped;
        bool hasTitle = false;
        char titleCopy[128] = {0};

        portENTER_CRITICAL(&m_audioMux);
        if (m_audioStateDirty) {
            hasState = true;
            st = m_pendingAudioState;
            m_audioStateDirty = false;
        }
        if (m_streamTitleDirty) {
            hasTitle = true;
            strncpy(titleCopy, m_pendingStreamTitle, sizeof(titleCopy) - 1);
            titleCopy[sizeof(titleCopy) - 1] = '\0';
            m_streamTitleDirty = false;
        }
        portEXIT_CRITICAL(&m_audioMux);

        if (hasState) {
            if (st == AudioEngine::State::Playing) {
                m_display.setConnecting(false);
            } else if (st == AudioEngine::State::Connecting) {
                m_display.setConnecting(true);
                m_display.setStreamTitle("");
            } else {
                m_display.setConnecting(false);
                m_display.setStreamTitle("");
            }
        }
        if (hasTitle) {
            m_display.setStreamTitle(titleCopy);
        }
    }

    if (!wifiOk) {
        if (m_wifiWasConnected) {
            m_wifiWasConnected = false;
            m_wifiDisconnectedSinceMs = now;
        }

        // Si acabamos de actualizar por OTA y llevamos >3 min sin WiFi -> rollback automático
        if (m_config.isOtaPending() && (now - m_bootMs >= OTA_ROLLBACK_NO_WIFI_MS)) {
            m_remoteOta.rollbackAndReboot(m_config, "Sin WiFi tras actualizacion OTA");
        }

        // Si llevamos >2 min sin WiFi (p. ej. cambio de router en Vigo), abrir portal AP de rescate
        if (!m_webPortal.isRescueApActive() && !m_config.isOtaPending() &&
            (now - m_wifiDisconnectedSinceMs >= WIFI_RESCUE_TIMEOUT_MS)) {
            Serial.println("[wifi] >2 min sin WiFi: abriendo portal AP de rescate automaticamente");
            enterRescueAp(false);
        }

        uint32_t retryInterval = m_webPortal.isRescueApActive() ? 30000UL : 10000UL;
        if (now - m_lastWifiAttemptMs >= retryInterval) {
            m_lastWifiAttemptMs = now;
            if (!m_webPortal.isRescueApActive()) {
                Serial.println("[wifi] Conexion WiFi perdida o pendiente... buscando mejor AP");
                WiFi.disconnect();
                delay(50);
                connectBestWifi();
            } else {
                // En modo AP+STA reintentar silenciosamente sin tumbar el AP (alternando red primaria/secundaria)
                const char* s1 = m_config.wifiSsid();
                const char* p1 = m_config.wifiPass();
                const char* s2 = m_config.wifiSsid2();
                const char* p2 = m_config.wifiPass2();
                bool ok1 = s1 && strlen(s1) > 0 && strcmp(s1, "TU_RED_WIFI") != 0;
                bool ok2 = s2 && strlen(s2) > 0 && strcmp(s2, "TU_SEGUNDA_RED_WIFI") != 0 && (!ok1 || strcmp(s1, s2) != 0);
                if (ok1 && ok2) {
                    if ((m_wifiFallbackIdx++ & 1) == 0) {
                        WiFi.begin(s1, p1);
                    } else {
                        WiFi.begin(s2, p2);
                    }
                } else if (ok1) {
                    WiFi.begin(s1, p1);
                } else if (ok2) {
                    WiFi.begin(s2, p2);
                }
            }
        }
    } else if (wifiOk && !m_wifiWasConnected) {
        m_wifiWasConnected = true;
        m_wifiConnectedAtMs = now;
        Serial.printf("[boot] wifi connected (IP: %s, BSSID: %s, RSSI: %d dBm, FW: v%s), iniciando OTA y servicios\n",
                      WiFi.localIP().toString().c_str(),
                      WiFi.BSSIDstr().c_str(),
                      (int)WiFi.RSSI(),
                      FW_VERSION);
        m_display.setWifi(true);
        setupOta();

        // Si el AP de rescate se abrió automáticamente por corte temporal de WiFi, cerrarlo al volver
        if (m_webPortal.isRescueApActive() && !m_manualRescueAp) {
            exitRescueAp();
        }

        if (m_standby) {
            Serial.println("[boot] Inicio en STANDBY: audio apagado, solicitando clima");
            m_weather.forceUpdate();
        } else {
            playStation(m_config.station());
        }
    }

    // Confirmar firmware recién instalado tras 20 s estable con WiFi
    if (wifiOk && !m_appConfirmed && (now - m_wifiConnectedAtMs >= OTA_STABLE_CONFIRM_MS)) {
        m_appConfirmed = true;
        m_remoteOta.confirmStableApp(m_config);
    }

    // Comprobación remota automática (solo en Standby para no cortar nunca la radio)
    if (wifiOk && m_standby && !m_webPortal.isRescueApActive()) {
        bool dueInitial  = !m_initialRemoteDone && (now - m_wifiConnectedAtMs >= REMOTE_CHECK_INITIAL_MS);
        bool duePeriodic = m_initialRemoteDone && (now - m_lastRemoteCheckMs >= REMOTE_CHECK_INTERVAL_MS);
        if (dueInitial || duePeriodic) {
            m_initialRemoteDone = true;
            m_lastRemoteCheckMs = now;
            m_pendingDailySync = false;
            m_pendingStandbyStationsSync = false;
            runRemoteStationsSync(false);
            runRemoteDailySync();
            runRemoteOtaCheck(false, false);
        } else {
            if (m_pendingStandbyStationsSync) {
                m_pendingStandbyStationsSync = false;
                if (m_lastStationsSyncMs == 0 || (now - m_lastStationsSyncMs >= 60000UL)) {
                    runRemoteStationsSync(false);
                }
            }
            if (m_pendingDailySync) {
                m_pendingDailySync = false;
                if (m_lastDailySyncMs == 0 || (now - m_lastDailySyncMs >= 60000UL)) {
                    runRemoteDailySync();
                }
            }
        }
    }

    if (now - m_lastBeatMs >= 5000) {
        m_lastBeatMs = now;
        struct tm ti;
        char timeStr[16] = "--:--:--";
        if (getLocalTime(&ti, 0)) {
            snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
        }
        int curRssi = wifiOk ? (int)WiFi.RSSI() : 0;
        char lastInfoCopy[sizeof(m_lastAudioInfo)];
        portENTER_CRITICAL(&m_audioMux);
        memcpy(lastInfoCopy, m_lastAudioInfo, sizeof(lastInfoCopy));
        portEXIT_CRITICAL(&m_audioMux);
        lastInfoCopy[sizeof(lastInfoCopy) - 1] = '\0';

        Serial.printf("[beat] %lu fw=%s wifi=%s(%d,%s) ip=%s time=%s st=%d/%u buf=%d run=%d vol=%u heap=%u minheap=%u psram=%u srate=%u samp=%lu peak=%d/%d last=\"%s\"\n",
                      (unsigned long)m_lastBeatMs,
                      FW_VERSION,
                      wifiOk ? "OK" : "NO",
                      curRssi,
                      wifiOk ? WiFi.BSSIDstr().c_str() : "-",
                      wifiOk ? WiFi.localIP().toString().c_str() : "-",
                      timeStr,
                      (int)m_audio.state(), (unsigned)stationsCount(), m_audio.bufferFilled(),
                      m_audio.isRunning() ? 1 : 0, m_audio.volume(),
                      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                      (unsigned)ESP.getFreePsram(), (unsigned)m_audio.sampleRate(),
                      (unsigned long)m_audio.dbgSamples(), (int)m_audio.dbgPcmPeak(), (int)m_audio.dbgOutPeak(),
                      lastInfoCopy);

        // Vigilancia de roaming: si la señal cae por debajo de -63 dBm de forma sostenida
        if (wifiOk && !m_webPortal.isRescueApActive() && curRssi < -63) {
            if (m_weakWifiCount < 255) m_weakWifiCount++;
            uint8_t threshold = (m_standby || m_audio.bufferFilled() < 15000) ? 2 : 6;
            if (m_weakWifiCount >= threshold && (now - m_lastRoamScanMs >= 60000 || m_lastRoamScanMs == 0)) {
                m_lastRoamScanMs = now;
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

    if (!m_webPortal.isRescueApActive()) {
        m_display.update(now);
    }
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
        m_config.setOtaPending(true);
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
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[ota] Servidor OTA activo en %s.local:%u (Web: http://%s.local/ | IP: %s)\n",
                  OTA_HOSTNAME, OTA_PORT, OTA_HOSTNAME, WiFi.localIP().toString().c_str());
}

void RadioApp::onInputEvent(InputController::Event ev) {
    // Mantener OK 8s alterna el portal WiFi de rescate en cualquier estado
    if (ev == InputController::Event::RescuePortal) {
        if (m_webPortal.isRescueApActive()) {
            exitRescueAp();
        } else {
            enterRescueAp(true);
        }
        return;
    }

    // Si estamos mostrando el portal de rescate, pulsar OK cierra el portal
    if (m_webPortal.isRescueApActive()) {
        if (ev == InputController::Event::EncoderClick) {
            exitRescueAp();
        }
        return;
    }

    if (m_standby) {
        if (ev == InputController::Event::EncoderClick) {
            Serial.println("[app] Despertando de standby via OK");
            m_standby = false;
            m_display.wake();
            playStation(m_config.station());
            return;
        }
        if (ev >= InputController::Event::PresetRecall1 &&
            ev <= InputController::Event::PresetRecall5) {
            uint8_t id = (uint8_t)ev - (uint8_t)InputController::Event::PresetRecall1;
            Serial.printf("[app] Despertando de standby via Preset %u\n", (unsigned)(id + 1));
            if (recallPreset(id)) {
                m_standby = false;
            }
            return;
        }
        if (m_display.isNightPowerSave()) {
            if (ev == InputController::Event::VolUp || ev == InputController::Event::VolDown ||
                ev == InputController::Event::PrevStation || ev == InputController::Event::NextStation) {
                m_display.triggerNightPeek();
            }
            return;
        }
        if (ev == InputController::Event::PrevStation) {
            m_display.standbyNavigate(-1);
        } else if (ev == InputController::Event::NextStation) {
            m_display.standbyNavigate(+1);
        } else if (ev == InputController::Event::VolUp || ev == InputController::Event::VolDown) {
            m_display.triggerNightPeek();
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
            m_pendingStandbyStationsSync = true;
            m_pendingDailySync = true;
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
    portENTER_CRITICAL(&m_audioMux);
    m_pendingAudioState = st;
    m_audioStateDirty = true;
    portEXIT_CRITICAL(&m_audioMux);
}

void RadioApp::onAudioInfo(uint8_t ev, const char* msg) {
    if (!msg) return;
    portENTER_CRITICAL(&m_audioMux);
    strncpy(m_lastAudioInfo, msg, sizeof(m_lastAudioInfo) - 1);
    m_lastAudioInfo[sizeof(m_lastAudioInfo) - 1] = '\0';
    portEXIT_CRITICAL(&m_audioMux);
    Serial.printf("[audio] (%u) %s\n", (unsigned)ev, msg);

    // Solo ev == 2 corresponde a Audio::evt_streamtitle (título ICY real)
    if (ev != 2) return;

    // Limpiar espacios extremos
    const char* start = msg;
    while (*start == ' ' || *start == '\t') start++;
    size_t len = strlen(start);
    while (len > 0 && (start[len - 1] == ' ' || start[len - 1] == '\t' ||
                       start[len - 1] == '\r' || start[len - 1] == '\n')) {
        len--;
    }

    char clean[128] = {0};
    if (len > 0) {
        if (len >= sizeof(clean)) len = sizeof(clean) - 1;
        memcpy(clean, start, len);
        clean[len] = '\0';
    }

    // Filtrar basura genérica o títulos idénticos al nombre de la emisora
    bool validIcy = (len >= 3);
    if (validIcy && (strcmp(clean, "-") == 0 || strcmp(clean, " - ") == 0 ||
                     strncmp(clean, "http://", 7) == 0 || strncmp(clean, "https://", 8) == 0)) {
        validIcy = false;
    }
    if (validIcy) {
        const char* stName = stationGet(m_config.station()).name;
        if (stName && strcasecmp(clean, stName) == 0) {
            validIcy = false;
        }
    }

    portENTER_CRITICAL(&m_audioMux);
    if (validIcy) {
        strncpy(m_pendingStreamTitle, clean, sizeof(m_pendingStreamTitle) - 1);
        m_pendingStreamTitle[sizeof(m_pendingStreamTitle) - 1] = '\0';
    } else {
        m_pendingStreamTitle[0] = '\0';
    }
    m_streamTitleDirty = true;
    portEXIT_CRITICAL(&m_audioMux);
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
    } else if (c == 'u' || c == 'U') {
        Serial.println("[cmd] Comprobando Pull OTA desde GitHub...");
        runRemoteOtaCheck(false, true);
    } else if (c == 'l' || c == 'L') {
        Serial.println("[cmd] Sincronizando stations.json desde GitHub...");
        runRemoteStationsSync(true);
    } else if (c == 'd' || c == 'D') {
        Serial.println("[cmd] Sincronizando daily.json desde GitHub...");
        runRemoteDailySync();
    } else if (c == 'w' || c == 'W') {
        onInputEvent(InputController::Event::RescuePortal);
    } else if (c == 'r' || c == 'R') {
        Serial.println("[cmd] Reiniciando...");
        delay(100);
        ESP.restart();
    }
}

void RadioApp::changeStation(int8_t delta) {
    uint8_t total = stationsCount();
    if (total == 0) return;
    int16_t nxt = (int16_t)m_config.station() + delta;
    if (nxt < 0) nxt = (int16_t)total - 1;
    if (nxt >= (int16_t)total) nxt = 0;
    playStation((uint8_t)nxt);
}

void RadioApp::playStation(uint8_t idx) {
    uint8_t total = stationsCount();
    if (total == 0) return;
    if (idx >= total) idx = 0;

    const Station& st = stationGet(idx);
    m_config.setStation(idx);
    m_config.setStationUrl(st.url);

    m_display.renderStation(idx, total, st.name, st.qrUrl);
    m_display.setStreamTitle("");
    m_display.setConnecting(true);
    m_display.setBufferPercent(0);

    m_audio.setStationTrimDb(st.trimDb);
    m_audio.play(st.url);
}

void RadioApp::savePreset(uint8_t id) {
    if (id >= PRESET_COUNT) return;
    uint8_t curSt = m_config.station();
    if (curSt >= stationsCount()) curSt = 0;
    const Station& st = stationGet(curSt);
    m_config.setPreset(id, curSt);
    m_config.setPresetUrl(id, st.url);
    m_config.save();
    m_display.showPresetSaved(id + 1, st.name);
    Serial.printf("[preset] Memorizado Preset %u -> emisora %u (%s)\n",
                  (unsigned)(id + 1), (unsigned)curSt, st.name);
}

bool RadioApp::recallPreset(uint8_t id) {
    if (id >= PRESET_COUNT) return false;

    const char* savedUrl = m_config.presetUrl(id);
    int8_t stIdx = -1;
    if (savedUrl && strlen(savedUrl) > 0) {
        stIdx = stationsFindByUrl(savedUrl);
        if (stIdx < 0) {
            Serial.printf("[preset] Preset %u apunta a emisora oculta/eliminada (%s)\n",
                          (unsigned)(id + 1), savedUrl);
            char hdr[20];
            snprintf(hdr, sizeof(hdr), "MEMORIA P%u", (unsigned)(id + 1));
            m_display.wake();
            m_display.showStatusMessage(hdr, "Emisora oculta", "Manten para guardar");
            delay(1500);
            if (m_standby) {
                m_display.showStandby();
            } else {
                const Station& cur = stationGet(m_config.station());
                m_display.renderStation(m_config.station(), stationsCount(), cur.name, cur.qrUrl);
            }
            return false;
        }
        m_config.setPreset(id, (uint8_t)stIdx);
    } else {
        uint8_t legacy = m_config.preset(id);
        stIdx = (legacy < stationsCount()) ? (int8_t)legacy : 0;
    }

    Serial.printf("[preset] Cargando Preset %u -> emisora %u (%s)\n",
                  (unsigned)(id + 1), (unsigned)stIdx, stationGet((uint8_t)stIdx).name);
    m_display.wake();
    playStation((uint8_t)stIdx);
    return true;
}

void RadioApp::syncVolume() {
    uint8_t vol = m_config.volume();
#if DSP_VOLUME_CEILING_ENABLED
    if (vol > DSP_VOLUME_CEILING_STEP) vol = DSP_VOLUME_CEILING_STEP;
#endif
    m_audio.setVolume(vol);
}
