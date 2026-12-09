#include "RemoteOta.h"

#include <memory>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

#include "../../include/config.h"

void RemoteOta::setStatus(const char* msg) {
    if (!msg) return;
    strncpy(m_lastStatus, msg, sizeof(m_lastStatus) - 1);
    m_lastStatus[sizeof(m_lastStatus) - 1] = '\0';
}

void RemoteOta::parseSemver(const char* v, int& maj, int& min, int& pat) {
    maj = 0; min = 0; pat = 0;
    if (!v) return;
    if (*v == 'v' || *v == 'V') v++;
    sscanf(v, "%d.%d.%d", &maj, &min, &pat);
}

bool RemoteOta::isNewerVersion(const char* remoteVer, const char* localVer) {
    int rMaj, rMin, rPat;
    int lMaj, lMin, lPat;
    parseSemver(remoteVer, rMaj, rMin, rPat);
    parseSemver(localVer,  lMaj, lMin, lPat);

    if (rMaj != lMaj) return rMaj > lMaj;
    if (rMin != lMin) return rMin > lMin;
    return rPat > lPat;
}

void RemoteOta::checkBootRollback(ConfigStorage& cfg) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running) {
        Serial.printf("[ota] Particion activa: %s (FW %s)\n", running->label, FW_VERSION);
    }

    if (!cfg.isOtaPending()) {
        return;
    }

    uint8_t fails = cfg.incrementOtaBootFails();
    Serial.printf("[ota] Firmware pendiente de validacion (arranque %u/%u)\n",
                  (unsigned)fails, (unsigned)OTA_MAX_BOOT_FAILS);

    if (fails >= OTA_MAX_BOOT_FAILS) {
        rollbackAndReboot(cfg, "Demasiados reinicios sin validar");
    }
}

void RemoteOta::confirmStableApp(ConfigStorage& cfg) {
    if (cfg.isOtaPending()) {
        cfg.clearOtaPending();
        esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        Serial.printf("[ota] Firmware v%s validado como estable (esp_ota=%d)\n",
                      FW_VERSION, (int)err);
    }
}

void RemoteOta::rollbackAndReboot(ConfigStorage& cfg, const char* reason) {
    Serial.printf("[ota] !!! ROLLBACK AUTOMATICO: %s !!!\n", reason ? reason : "error");
    cfg.clearOtaPending();

    const esp_partition_t* prev = esp_ota_get_next_update_partition(nullptr);
    if (prev != nullptr) {
        esp_err_t err = esp_ota_set_boot_partition(prev);
        if (err == ESP_OK) {
            Serial.printf("[ota] Restaurando particion anterior: %s. Reiniciando...\n", prev->label);
            delay(300);
            ESP.restart();
            return;
        }
        Serial.printf("[ota] Error seleccionando particion anterior (%d)\n", (int)err);
    }

    // Fallback a API nativa si el bootloader soporta rollback directo
    esp_ota_mark_app_invalid_rollback_and_reboot();
}

RemoteOta::Result RemoteOta::checkAndUpdate(ConfigStorage& cfg,
                                            const char* manifestUrl,
                                            bool force,
                                            StartCb onStart,
                                            ProgressCb onProgress,
                                            EndCb onEnd,
                                            ErrorCb onError) {
    if (!manifestUrl || strlen(manifestUrl) < 8) {
        setStatus("URL manifiesto invalida");
        return Result::ManifestError;
    }

    Serial.printf("[ota] Comprobando actualizacion remota: %s\n", manifestUrl);
    setStatus("Comprobando...");

    String payload;
    {
        WiFiClientSecure client;
        client.setInsecure();
        client.setTimeout(15000);

        HTTPClient http;
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setTimeout(15000);

        if (!http.begin(client, manifestUrl)) {
            setStatus("Error conexion HTTPS");
            client.stop();
            return Result::NetworkError;
        }

        int code = http.GET();
        if (code != HTTP_CODE_OK) {
            char buf[48];
            snprintf(buf, sizeof(buf), "Manifiesto HTTP %d", code);
            setStatus(buf);
            Serial.printf("[ota] %s\n", buf);
            http.end();
            client.stop();
            return Result::NetworkError;
        }

        payload = http.getString();
        http.end();
        client.stop();
    }

    JsonDocument doc;
    DeserializationError jerr = deserializeJson(doc, payload);
    if (jerr) {
        setStatus("Error parseando version.json");
        Serial.printf("[ota] JSON error: %s\n", jerr.c_str());
        return Result::ManifestError;
    }

    const char* remoteVer    = doc["version"] | "";
    const char* binUrl       = doc["url"]     | "";
    const char* expectedSha  = doc["sha256"]  | "";
    if (strlen(remoteVer) == 0 || strlen(binUrl) < 8) {
        setStatus("Manifiesto incompleto");
        return Result::ManifestError;
    }

    bool verifySha = (strlen(expectedSha) == 64);
    if (!verifySha && strlen(expectedSha) > 0) {
        setStatus("SHA-256 invalido en manifiesto");
        return Result::ManifestError;
    }

    strncpy(m_lastRemoteVer, remoteVer, sizeof(m_lastRemoteVer) - 1);
    m_lastRemoteVer[sizeof(m_lastRemoteVer) - 1] = '\0';

    if (!force && !isNewerVersion(remoteVer, FW_VERSION)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "Al dia (v%s)", FW_VERSION);
        setStatus(buf);
        Serial.printf("[ota] Firmware al dia (actual=%s, remoto=%s)\n", FW_VERSION, remoteVer);
        return Result::UpToDate;
    }

    Serial.printf("[ota] Nueva version disponible: %s -> %s\n", FW_VERSION, remoteVer);
    Serial.printf("[ota] Descargando binario: %s\n", binUrl);

    if (onStart) onStart(remoteVer);

    WiFiClientSecure binClient;
    binClient.setInsecure();
    binClient.setTimeout(20000);

    HTTPClient binHttp;
    binHttp.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    binHttp.setTimeout(20000);

    if (!binHttp.begin(binClient, binUrl)) {
        setStatus("Error iniciando descarga");
        if (onError) onError("Conn Error");
        binClient.stop();
        return Result::NetworkError;
    }

    int binCode = binHttp.GET();
    if (binCode != HTTP_CODE_OK) {
        char buf[48];
        snprintf(buf, sizeof(buf), "Binario HTTP %d", binCode);
        setStatus(buf);
        Serial.printf("[ota] %s\n", buf);
        if (onError) onError(buf);
        binHttp.end();
        binClient.stop();
        return Result::NetworkError;
    }

    int contentLength = binHttp.getSize();
    if (contentLength <= 0) {
        setStatus("Tamano binario desconocido");
        if (onError) onError("Bad Size");
        binHttp.end();
        binClient.stop();
        return Result::FlashError;
    }

    if (!Update.begin((size_t)contentLength, U_FLASH)) {
        setStatus("Sin espacio OTA");
        Serial.printf("[ota] Update.begin fallo: %s\n", Update.errorString());
        if (onError) onError("No Space");
        binHttp.end();
        binClient.stop();
        return Result::FlashError;
    }

    auto* stream = binHttp.getStreamPtr();
    constexpr size_t BUFF_SIZE = 4096;
    std::unique_ptr<uint8_t[]> buff(new (std::nothrow) uint8_t[BUFF_SIZE]);
    if (!buff) {
        setStatus("Sin memoria RAM");
        Update.abort();
        if (onError) onError("No RAM");
        binHttp.end();
        binClient.stop();
        return Result::FlashError;
    }
    size_t written = 0;
    uint8_t lastPct = 255;
    uint32_t lastDataMs = millis();

    mbedtls_sha256_context shaCtx;
    if (verifySha) {
        mbedtls_sha256_init(&shaCtx);
        mbedtls_sha256_starts(&shaCtx, 0);
    }

    while (written < (size_t)contentLength) {
        size_t avail = stream->available();
        if (avail > 0) {
            size_t toRead = (avail > BUFF_SIZE) ? BUFF_SIZE : avail;
            int readBytes = stream->readBytes(buff.get(), toRead);
            if (readBytes > 0) {
                lastDataMs = millis();
                if (verifySha) {
                    mbedtls_sha256_update(&shaCtx, buff.get(), (size_t)readBytes);
                }
                size_t w = Update.write(buff.get(), (size_t)readBytes);
                if (w != (size_t)readBytes) {
                    setStatus("Error escribiendo flash");
                    Serial.printf("[ota] Update.write fallo: %s\n", Update.errorString());
                    if (verifySha) mbedtls_sha256_free(&shaCtx);
                    Update.abort();
                    if (onError) onError("Write Fail");
                    binHttp.end();
                    binClient.stop();
                    return Result::FlashError;
                }
                written += w;

                uint8_t pct = (uint8_t)((written * 100UL) / (size_t)contentLength);
                if (pct != lastPct && (pct % 5 == 0 || pct == 100)) {
                    lastPct = pct;
                    Serial.printf("[ota] Descarga: %u%% (%u/%d)\n",
                                  (unsigned)pct, (unsigned)written, contentLength);
                    if (onProgress) onProgress((unsigned int)written, (unsigned int)contentLength);
                }
            }
        } else {
            if (!binHttp.connected() && written < (size_t)contentLength) {
                break;
            }
            if (millis() - lastDataMs > 15000) {
                setStatus("Timeout descarga OTA");
                if (verifySha) mbedtls_sha256_free(&shaCtx);
                Update.abort();
                if (onError) onError("Timeout");
                binHttp.end();
                binClient.stop();
                return Result::NetworkError;
            }
            delay(2);
        }
        yield();
    }

    binHttp.end();
    binClient.stop();

    if (verifySha) {
        uint8_t hash[32];
        mbedtls_sha256_finish(&shaCtx, hash);
        mbedtls_sha256_free(&shaCtx);

        char computedSha[65];
        for (int i = 0; i < 32; ++i) {
            snprintf(computedSha + (i * 2), 3, "%02x", hash[i]);
        }
        computedSha[64] = '\0';

        if (strcasecmp(computedSha, expectedSha) != 0) {
            setStatus("SHA-256 no coincide");
            Serial.printf("[ota] ERROR SHA-256: esperado=%s calculado=%s\n", expectedSha, computedSha);
            Update.abort();
            if (onError) onError("Bad SHA256");
            return Result::FlashError;
        }
        Serial.printf("[ota] SHA-256 verificado OK: %s\n", computedSha);
    } else {
        Serial.println("[ota] Aviso: version.json sin campo sha256; omitiendo verificacion de hash");
    }

    if (written != (size_t)contentLength || !Update.end(true)) {
        setStatus("Verificacion OTA fallida");
        Serial.printf("[ota] Update.end fallo (%u/%d): %s\n",
                      (unsigned)written, contentLength, Update.errorString());
        Update.abort();
        if (onError) onError("Verify Fail");
        return Result::FlashError;
    }

    // Marcar verificación pendiente para activar rollback automático si el nuevo FW falla
    cfg.setOtaPending(true);
    setStatus("Actualizado, reiniciando");
    Serial.printf("[ota] Actualizacion remota a v%s completada. Reiniciando...\n", remoteVer);

    if (onEnd) onEnd();
    delay(600);
    ESP.restart();
    return Result::Updated;
}
