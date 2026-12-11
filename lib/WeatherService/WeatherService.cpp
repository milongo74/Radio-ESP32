#include "WeatherService.h"

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>

#include "../../include/config.h"

namespace {

uint32_t computeBackoffMs(uint8_t failures) {
    if (failures <= 1) return 30UL * 1000UL;      // 30 s
    if (failures == 2) return 60UL * 1000UL;      // 60 s
    return 5UL * 60UL * 1000UL;                   // 5 min
}

bool parseLocation(JsonObjectConst obj, float& temp, WeatherCondition& cond,
                   bool& isDay, int& rise, int& set,
                   WeatherCondition (*mapper)(int)) {
    if (obj.isNull() || obj["error"].as<bool>()) {
        return false;
    }

    JsonObjectConst cur = obj["current"].as<JsonObjectConst>();
    if (cur.isNull()) {
        return false;
    }

    if (!cur["temperature_2m"].is<float>() || !cur["weather_code"].is<int>()) {
        return false;
    }

    float t = cur["temperature_2m"].as<float>();
    if (isnan(t) || t < -50.0f || t > 65.0f) {
        return false;
    }

    int wCode = cur["weather_code"].as<int>();
    temp = t;
    cond = mapper(wCode);
    if (cur["is_day"].is<int>()) {
        isDay = (cur["is_day"].as<int>() == 1);
    }

    const char* sunriseStr = obj["daily"]["sunrise"][0] | "";
    const char* sunsetStr  = obj["daily"]["sunset"][0]  | "";
    const char* tRise = strchr(sunriseStr, 'T');
    const char* tSet  = strchr(sunsetStr, 'T');
    if (tRise && strlen(tRise) >= 6) {
        rise = atoi(tRise + 1) * 60 + atoi(tRise + 4);
    }
    if (tSet && strlen(tSet) >= 6) {
        set = atoi(tSet + 1) * 60 + atoi(tSet + 4);
    }

    return true;
}

} // namespace

void WeatherService::begin() {
    m_hasData = false;
    m_temp = 0.0f;
    m_condition = WeatherCondition::Unknown;
    m_isDay = true;
    m_lastSuccessVigoMs = 0;

    m_hasDataYecla = false;
    m_tempYecla = 0.0f;
    m_conditionYecla = WeatherCondition::Unknown;
    m_isDayYecla = true;
    m_lastSuccessYeclaMs = 0;

    m_lastAttemptMs = 0;
    m_retryIntervalMs = WEATHER_REFRESH_MS;
    m_consecutiveFailures = 0;
    m_forceUpdate = true;
}

void WeatherService::update(uint32_t now) {
    if (!WiFi.isConnected()) return;

    if (m_forceUpdate || (now - m_lastAttemptMs >= m_retryIntervalMs)) {
        m_forceUpdate = false;
        m_lastAttemptMs = now;
        if (fetch()) {
            m_consecutiveFailures = 0;
            m_retryIntervalMs = WEATHER_REFRESH_MS;
        } else {
            if (m_consecutiveFailures < 255) m_consecutiveFailures++;
            m_retryIntervalMs = computeBackoffMs(m_consecutiveFailures);
            Serial.printf("[weather] Reintento en %lu s (fallo #%u)\n",
                          (unsigned long)(m_retryIntervalMs / 1000UL),
                          (unsigned)m_consecutiveFailures);
        }
    }
}

void WeatherService::forceUpdate() {
    m_forceUpdate = true;
}

bool WeatherService::hasValidData(uint32_t now) const {
    if (!m_hasData) return false;
    return (now - m_lastSuccessVigoMs <= WEATHER_EXPIRATION_MS);
}

bool WeatherService::hasValidDataYecla(uint32_t now) const {
    if (!m_hasDataYecla) return false;
    return (now - m_lastSuccessYeclaMs <= WEATHER_EXPIRATION_MS);
}

bool WeatherService::fetch() {
    if (!WiFi.isConnected()) return false;

    HTTPClient http;
    WiFiClient client;
    http.setTimeout(5000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setUserAgent("ESP32-Radio/2.0");

    char url[288];
    snprintf(url, sizeof(url),
             "http://api.open-meteo.com/v1/forecast?latitude=%.4f,%.4f&longitude=%.4f,%.4f"
             "&current=temperature_2m,weather_code,is_day&daily=sunrise,sunset"
             "&forecast_days=1&timezone=Europe%%2FMadrid",
             WEATHER_LATITUDE, WEATHER_YECLA_LATITUDE,
             WEATHER_LONGITUDE, WEATHER_YECLA_LONGITUDE);

    if (!http.begin(client, url)) {
        Serial.println("[weather] Error en http.begin");
        return false;
    }

    bool anySuccess = false;
    int code = http.GET();
    if (code == HTTP_CODE_OK) {
        String payload = http.getString();
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, payload);
        if (!err) {
            uint32_t now = millis();
            if (doc.is<JsonArray>() && doc.size() >= 2) {
                bool okVigo  = parseLocation(doc[0].as<JsonObjectConst>(),
                                             m_temp, m_condition, m_isDay,
                                             m_sunriseMinute, m_sunsetMinute,
                                             &WeatherService::mapWmoCode);
                bool okYecla = parseLocation(doc[1].as<JsonObjectConst>(),
                                             m_tempYecla, m_conditionYecla, m_isDayYecla,
                                             m_sunriseMinuteYecla, m_sunsetMinuteYecla,
                                             &WeatherService::mapWmoCode);
                if (okVigo) {
                    m_hasData = true;
                    m_lastSuccessVigoMs = now;
                }
                if (okYecla) {
                    m_hasDataYecla = true;
                    m_lastSuccessYeclaMs = now;
                }
                anySuccess = (okVigo && okYecla);
                Serial.printf("[weather] Vigo(%s): %.1f C cond=%d day=%d | Yecla(%s): %.1f C cond=%d day=%d\n",
                              okVigo ? "OK" : "ERR", m_temp, (int)m_condition, m_isDay ? 1 : 0,
                              okYecla ? "OK" : "ERR", m_tempYecla, (int)m_conditionYecla, m_isDayYecla ? 1 : 0);
            } else {
                Serial.printf("[weather] Respuesta JSON inesperada (array=%d, size=%u)\n",
                              doc.is<JsonArray>() ? 1 : 0, (unsigned)doc.size());
            }
        } else {
            Serial.printf("[weather] Error parseando JSON: %s\n", err.c_str());
        }
    } else {
        Serial.printf("[weather] HTTP error: %d\n", code);
    }

    http.end();
    client.stop();
    return anySuccess;
}

WeatherCondition WeatherService::mapWmoCode(int code) {
    if (code == 0) {
        return WeatherCondition::Sun;
    }
    if (code == 1 || code == 2) {
        return WeatherCondition::PartlyCloudy;
    }
    if (code == 3) {
        return WeatherCondition::Cloud;
    }
    if (code == 45 || code == 48) {
        return WeatherCondition::Fog;
    }
    if (code >= 51 && code <= 57) {
        return WeatherCondition::Drizzle;
    }
    if (code == 61 || code == 63 || code == 66 || code == 67 || code == 80 || code == 81) {
        return WeatherCondition::Rain;
    }
    if (code == 65 || code == 82) {
        return WeatherCondition::HeavyRain;
    }
    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
        return WeatherCondition::Snow;
    }
    if (code >= 95 && code <= 99) {
        return WeatherCondition::Storm;
    }
    return WeatherCondition::Unknown;
}
