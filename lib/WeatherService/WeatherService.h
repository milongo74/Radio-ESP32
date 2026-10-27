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
    float temperature() const;
    WeatherCondition condition() const;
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
    int              m_sunriseMinute = 8 * 60 + 48;
    int              m_sunsetMinute = 19 * 60 + 51;

    bool             m_hasDataYecla = false;
    float            m_tempYecla = 0.0f;
    WeatherCondition m_conditionYecla = WeatherCondition::Unknown;
    bool             m_isDayYecla = true;
    int              m_sunriseMinuteYecla = 8 * 60 + 14;
    int              m_sunsetMinuteYecla = 19 * 60 + 25;

    uint32_t         m_lastSuccessMs = 0;
    uint32_t         m_lastAttemptMs = 0;
    bool             m_forceUpdate = true;

    void fetch();
    static WeatherCondition mapWmoCode(int code);
};
