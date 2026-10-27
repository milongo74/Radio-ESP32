#include "WeatherService.h"

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>

#include "../../include/config.h"

void WeatherService::begin() {
    m_hasData = false;
    m_temp = 0.0f;
    m_condition = WeatherCondition::Unknown;
    m_hasDataYecla = false;
    m_tempYecla = 0.0f;
    m_conditionYecla = WeatherCondition::Unknown;
    m_lastSuccessMs = 0;
    m_lastAttemptMs = 0;
    m_forceUpdate = true;
}

void WeatherService::update(uint32_t now) {
    if (!WiFi.isConnected()) return;

    if (m_forceUpdate) {
        m_forceUpdate = false;
        m_lastAttemptMs = now;
        fetch();
        return;
    }

    if (now - m_lastAttemptMs >= WEATHER_REFRESH_MS) {
        m_lastAttemptMs = now;
        fetch();
    }
}

void WeatherService::forceUpdate() {
    m_forceUpdate = true;
}

bool WeatherService::hasValidData(uint32_t now) const {
    if (!m_hasData) return false;
    return (now - m_lastSuccessMs <= WEATHER_EXPIRATION_MS);
}

bool WeatherService::hasValidDataYecla(uint32_t now) const {
    if (!m_hasDataYecla) return false;
    return (now - m_lastSuccessMs <= WEATHER_EXPIRATION_MS);
}

float WeatherService::temperature() const {
    return m_temp;
}

WeatherCondition WeatherService::condition() const {
    return m_condition;
}

void WeatherService::fetch() {
    if (!WiFi.isConnected()) return;

    HTTPClient http;
    WiFiClient client;
    http.setTimeout(5000);
    http.setUserAgent("ESP32-Radio/1.0");

    char url[256];
    snprintf(url, sizeof(url),
             "http://api.open-meteo.com/v1/forecast?latitude=%.4f,%.4f&longitude=%.4f,%.4f&current=temperature_2m,weather_code,is_day&daily=sunrise,sunset&timezone=Europe%%2FMadrid",
             WEATHER_LATITUDE, WEATHER_YECLA_LATITUDE,
             WEATHER_LONGITUDE, WEATHER_YECLA_LONGITUDE);

    if (!http.begin(client, url)) {
        Serial.println("[weather] Error en http.begin");
        return;
    }

    int code = http.GET();
    if (code == HTTP_CODE_OK) {
        String payload = http.getString();
        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, payload);
        if (!err) {
            auto parseLoc = [](JsonObjectConst obj, float &temp, WeatherCondition &cond, bool &isDay, int &rise, int &set) {
                temp = obj["current"]["temperature_2m"] | 0.0f;
                int wCode = obj["current"]["weather_code"] | 0;
                isDay = (obj["current"]["is_day"] | 1) == 1;
                cond = mapWmoCode(wCode);

                const char* sunriseStr = obj["daily"]["sunrise"][0] | "";
                const char* sunsetStr = obj["daily"]["sunset"][0] | "";
                const char* tRise = strchr(sunriseStr, 'T');
                const char* tSet = strchr(sunsetStr, 'T');
                if (tRise && strlen(tRise) >= 6) {
                    rise = atoi(tRise + 1) * 60 + atoi(tRise + 4);
                }
                if (tSet && strlen(tSet) >= 6) {
                    set = atoi(tSet + 1) * 60 + atoi(tSet + 4);
                }
            };

            if (doc.is<JsonArray>()) {
                JsonObjectConst vigoObj = doc[0];
                JsonObjectConst yeclaObj = doc[1];
                parseLoc(vigoObj, m_temp, m_condition, m_isDay, m_sunriseMinute, m_sunsetMinute);
                m_hasData = true;

                parseLoc(yeclaObj, m_tempYecla, m_conditionYecla, m_isDayYecla, m_sunriseMinuteYecla, m_sunsetMinuteYecla);
                m_hasDataYecla = true;

                m_lastSuccessMs = millis();
                Serial.printf("[weather] Actualizado Vigo: %.1f C, cond %d | Yecla: %.1f C, cond %d (is_day: V=%d, Y=%d)\n",
                              m_temp, (int)m_condition, m_tempYecla, (int)m_conditionYecla,
                              m_isDay ? 1 : 0, m_isDayYecla ? 1 : 0);
            } else {
                JsonObjectConst single = doc.as<JsonObjectConst>();
                parseLoc(single, m_temp, m_condition, m_isDay, m_sunriseMinute, m_sunsetMinute);
                m_hasData = true;
                m_lastSuccessMs = millis();
                Serial.printf("[weather] Actualizado Vigo (solo): %.1f C, cond %d\n", m_temp, (int)m_condition);
            }
        } else {
            Serial.printf("[weather] Error parseando JSON: %s\n", err.c_str());
        }
    } else {
        Serial.printf("[weather] HTTP error: %d\n", code);
    }
    http.end();
    client.stop();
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
    if (code == 61 || code == 63 || code == 66 || code == 67) {
        return WeatherCondition::Rain;
    }
    if (code == 65 || (code >= 80 && code <= 82)) {
        return WeatherCondition::HeavyRain;
    }
    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
        return WeatherCondition::Snow;
    }
    if (code >= 95 && code <= 99) {
        return WeatherCondition::Storm;
    }
    return WeatherCondition::Cloud;
}
