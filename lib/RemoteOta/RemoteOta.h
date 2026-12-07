#pragma once

#include <Arduino.h>
#include <functional>

#include "ConfigStorage.h"

class RemoteOta {
public:
    enum class Result : uint8_t {
        UpToDate,
        Updated,
        NetworkError,
        ManifestError,
        FlashError,
    };

    using StartCb    = std::function<void(const char* newVersion)>;
    using ProgressCb = std::function<void(unsigned int done, unsigned int total)>;
    using EndCb      = std::function<void()>;
    using ErrorCb    = std::function<void(const char* errMsg)>;

    // Llamar al inicio de setup(): si un firmware recién instalado falla repetidamente, revierte
    void checkBootRollback(ConfigStorage& cfg);

    // Llamar cuando el sistema lleva conectado de forma estable (cancela rollback pendiente)
    void confirmStableApp(ConfigStorage& cfg);

    // Revierte explícitamente a la partición OTA anterior y reinicia
    void rollbackAndReboot(ConfigStorage& cfg, const char* reason);

    // Comprueba version.json en GitHub Releases y actualiza si hay versión superior
    Result checkAndUpdate(ConfigStorage& cfg,
                          const char* manifestUrl,
                          bool force = false,
                          StartCb onStart = nullptr,
                          ProgressCb onProgress = nullptr,
                          EndCb onEnd = nullptr,
                          ErrorCb onError = nullptr);

    const char* lastStatus() const { return m_lastStatus; }
    const char* lastRemoteVersion() const { return m_lastRemoteVer; }

    static bool isNewerVersion(const char* remoteVer, const char* localVer);

private:
    char m_lastStatus[64]    = "Sin comprobar";
    char m_lastRemoteVer[24] = "-";

    void setStatus(const char* msg);
    static void parseSemver(const char* v, int& maj, int& min, int& pat);
};
