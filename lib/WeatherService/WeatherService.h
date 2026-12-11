#pragma once

#include <Arduino.h>

enum class WeatherCondition : uint8_t {
    Unknown,
    Sun,
    PartlyCloudy,
    Cloud,
    Fog,
    Drizzle,
    Rain,
    HeavyRain,
    Storm,
    Snow
};

class WeatherService {
public:
    void begin();
    void update(uint32_t now);
    void forceUpdate();

    bool hasValidData(uint32_t now) const;
    float temperature() const { return m_temp; }
    WeatherCondition condition() const { return m_condition; }
    bool isDay() const { return m_isDay; }
    int sunriseMinute() const { return m_sunriseMinute; }
    int sunsetMinute() const { return m_sunsetMinute; }

    bool hasValidDataYecla(uint32_t now) const;
    float temperatureYecla() const { return m_tempYecla; }
    WeatherCondition conditionYecla() const { return m_conditionYecla; }
    bool isDayYecla() const { return m_isDayYecla; }
    int sunriseMinuteYecla() const { return m_sunriseMinuteYecla; }
    int sunsetMinuteYecla() const { return m_sunsetMinuteYecla; }

private:
    bool             m_hasData = false;
    float            m_temp = 0.0f;
    WeatherCondition m_condition = WeatherCondition::Unknown;
    bool             m_isDay = true;
    int              m_sunriseMinute = 8 * 60 + 30;
    int              m_sunsetMinute = 19 * 60 + 30;
    uint32_t         m_lastSuccessVigoMs = 0;

    bool             m_hasDataYecla = false;
    float            m_tempYecla = 0.0f;
    WeatherCondition m_conditionYecla = WeatherCondition::Unknown;
    bool             m_isDayYecla = true;
    int              m_sunriseMinuteYecla = 8 * 60 + 0;
    int              m_sunsetMinuteYecla = 19 * 60 + 0;
    uint32_t         m_lastSuccessYeclaMs = 0;

    uint32_t         m_lastAttemptMs = 0;
    uint32_t         m_retryIntervalMs = 0;
    uint8_t          m_consecutiveFailures = 0;
    bool             m_forceUpdate = true;

    bool fetch();
    static WeatherCondition mapWmoCode(int code);
};
