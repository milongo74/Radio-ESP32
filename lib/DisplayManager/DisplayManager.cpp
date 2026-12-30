#include "DisplayManager.h"

#include <qrcode.h>
#include "WeatherIcons.h"
#include "../../include/config.h"

namespace {

inline void i2cRelease(uint8_t pin) {
    pinMode(pin, INPUT_PULLUP);
}

inline void i2cPullLow(uint8_t pin) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}

void recoverI2cBus(uint8_t scl, uint8_t sda) {
    i2cRelease(sda);
    i2cRelease(scl);
    delayMicroseconds(10);

    for (uint8_t i = 0; i < 9; ++i) {
        if (digitalRead(sda) == HIGH) break;
        i2cPullLow(scl);
        delayMicroseconds(10);
        i2cRelease(scl);
        delayMicroseconds(10);
    }

    i2cPullLow(sda);
    delayMicroseconds(10);
    i2cRelease(scl);
    delayMicroseconds(10);
    i2cRelease(sda);
    delayMicroseconds(10);
}

bool probeI2cAck(uint8_t scl, uint8_t sda, uint8_t addr7) {
    i2cRelease(sda);
    i2cRelease(scl);
    delayMicroseconds(10);

    i2cPullLow(sda);
    delayMicroseconds(10);
    i2cPullLow(scl);
    delayMicroseconds(10);

    uint8_t byte = static_cast<uint8_t>(addr7 << 1);
    for (int8_t bit = 7; bit >= 0; --bit) {
        if (byte & (1U << bit)) i2cRelease(sda);
        else i2cPullLow(sda);
        delayMicroseconds(5);
        i2cRelease(scl);
        delayMicroseconds(10);
        i2cPullLow(scl);
        delayMicroseconds(5);
    }

    i2cRelease(sda);
    delayMicroseconds(5);
    i2cRelease(scl);
    delayMicroseconds(10);
    bool ack = (digitalRead(sda) == LOW);
    i2cPullLow(scl);
    delayMicroseconds(5);

    i2cPullLow(sda);
    delayMicroseconds(5);
    i2cRelease(scl);
    delayMicroseconds(10);
    i2cRelease(sda);
    delayMicroseconds(10);

    return ack;
}

static const char* const DOW_SHORT_ES[7] = {"DOM", "LUN", "MAR", "MIÉ", "JUE", "VIE", "SÁB"};
static const char* const MON_SHORT_ES[12] = {
    "ENE", "FEB", "MAR", "ABR", "MAY", "JUN",
    "JUL", "AGO", "SEP", "OCT", "NOV", "DIC"
};
static const char* const MON_FULL_ES[12] = {
    "ENERO", "FEBRERO", "MARZO", "ABRIL", "MAYO", "JUNIO",
    "JULIO", "AGOSTO", "SEPTIEMBRE", "OCTUBRE", "NOVIEMBRE", "DICIEMBRE"
};

// Icono pequeño de nota musical (7x8 XBM LSB-first)
static const uint8_t ICON_NOTE_7X8[] PROGMEM = {
    0x78, 0x48, 0x48, 0x48, 0x4E, 0x7E, 0x76, 0x00
};

// Icono pequeño de altavoz (8x8 XBM LSB-first)
static const uint8_t ICON_SPK_8X8[] PROGMEM = {
    0x10, 0x18, 0x5F, 0x9F, 0x9F, 0x5F, 0x18, 0x10
};

// Icono pequeño de estrella (7x7 XBM LSB-first)
static const uint8_t ICON_STAR_7X7[] PROGMEM = {
    0x08, 0x08, 0x7F, 0x3E, 0x1C, 0x36, 0x22
};

} // namespace

void DisplayManager::begin() {
    Serial.printf("[oled] Configurando OLED SH1106 via Hardware I2C 400 kHz (SCL=GPIO %d, SDA=GPIO %d)...\n",
                  PIN_OLED_SCL, PIN_OLED_SDA);

    delay(250);
    recoverI2cBus(PIN_OLED_SCL, PIN_OLED_SDA);

    bool oledReady = false;
    for (uint8_t attempt = 1; attempt <= 6; ++attempt) {
        if (probeI2cAck(PIN_OLED_SCL, PIN_OLED_SDA, OLED_ADDR)) {
            oledReady = true;
            if (attempt > 1) {
                Serial.printf("[oled] SH1106 listo tras %u intentos\n", (unsigned)attempt);
            }
            break;
        }
        delay(100);
        recoverI2cBus(PIN_OLED_SCL, PIN_OLED_SDA);
    }
    if (!oledReady) {
        Serial.println("[oled] Aviso: sin ACK previo en 0x3C, intentando inicializar igualmente");
    }

    m_present = true;
    Wire.setTimeOut(50);
    m_disp.setBusClock(400000);
    m_disp.begin();
    m_disp.enableUTF8Print();
    delay(20);
    m_disp.setPowerSave(0);
    m_disp.setContrast(40);
    m_appliedContrast = 40;
    m_standby = true;
    m_carouselStep = 0;
    m_activeView = StandbyView::Clock;
    m_viewStartedMs = millis();
    m_dirty = true;
    drawStandby(millis());

    Serial.println("[oled] Display iniciado en modo Standby v3 (HW I2C 400 kHz, UTF-8)");
}

void DisplayManager::setStationInfo(uint8_t index, uint8_t count, const char* name, const char* qrUrl) {
    m_stationIndex = index;
    m_stationCount = count;
    strncpy(m_stationName, name ? name : "", sizeof(m_stationName) - 1);
    m_stationName[sizeof(m_stationName) - 1] = '\0';
    updateQrCache(qrUrl);
}

void DisplayManager::renderStation(uint8_t index, uint8_t count, const char* name, const char* qrUrl) {
    if (m_standby) {
        wake();
    }
    m_overlay = Overlay::None;
    m_stationIndex = index;
    m_stationCount = count;
    strncpy(m_stationName, name ? name : "", sizeof(m_stationName) - 1);
    m_stationName[sizeof(m_stationName) - 1] = '\0';
    updateQrCache(qrUrl);
    m_dirty = true;
}

void DisplayManager::updateQrCache(const char* qrUrl) {
    const char* safe = qrUrl ? qrUrl : "";
    if (strncmp(m_stationQrUrl, safe, sizeof(m_stationQrUrl) - 1) == 0) {
        return;
    }
    strncpy(m_stationQrUrl, safe, sizeof(m_stationQrUrl) - 1);
    m_stationQrUrl[sizeof(m_stationQrUrl) - 1] = '\0';
    m_qrReady = false;
    m_qrSize = 0;

    size_t len = strlen(m_stationQrUrl);
    if (len < 4) return;

    bool isAlnum = true;
    for (size_t i = 0; i < len; ++i) {
        char c = m_stationQrUrl[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                  c == ' ' || c == '$' || c == '%' || c == '*' ||
                  c == '+' || c == '-' || c == '.' || c == '/' || c == ':';
        if (!ok) {
            isAlnum = false;
            break;
        }
    }

    uint8_t version = 0;
    if ((isAlnum && len <= 47) || (!isAlnum && len <= 32)) {
        version = 2; // 25x25 -> 50x50 px + 7 px marco blanco por lado
    } else if ((isAlnum && len <= 77) || (!isAlnum && len <= 53)) {
        version = 3; // 29x29 -> 58x58 px + 3 px marco blanco por lado
    } else {
        Serial.printf("[oled] QR URL demasiado larga (%u chars) para 64px\n", (unsigned)len);
        return;
    }

    QRCode qr;
    uint8_t buf[128];
    if (qrcode_getBufferSize(version) > sizeof(buf)) return;
    qrcode_initText(&qr, buf, version, ECC_LOW, m_stationQrUrl);

    memset(m_qrBits, 0, sizeof(m_qrBits));
    for (uint8_t y = 0; y < qr.size; ++y) {
        for (uint8_t x = 0; x < qr.size; ++x) {
            if (qrcode_getModule(&qr, x, y)) {
                uint16_t bitIdx = (uint16_t)y * qr.size + x;
                m_qrBits[bitIdx >> 3] |= (uint8_t)(1U << (bitIdx & 7));
            }
        }
    }
    m_qrSize = qr.size;
    m_qrReady = true;
    Serial.printf("[oled] QR generado v%u (%ux%u) para %s\n",
                  (unsigned)version, (unsigned)m_qrSize, (unsigned)m_qrSize, m_stationQrUrl);
}

bool DisplayManager::getQrModule(uint8_t x, uint8_t y) const {
    if (!m_qrReady || x >= m_qrSize || y >= m_qrSize) return false;
    uint16_t bitIdx = (uint16_t)y * m_qrSize + x;
    return (m_qrBits[bitIdx >> 3] & (uint8_t)(1U << (bitIdx & 7))) != 0;
}

void DisplayManager::showVolume(uint8_t vol) {
    m_overlay = Overlay::Volume;
    m_overlayValue = vol;
    m_overlayUntil = millis() + VOLUME_OVERLAY_MS;
    m_dirty = true;
}

void DisplayManager::showPresetSaved(uint8_t presetNum, const char* stationName) {
    if (stationName && stationName[0] != '\0') {
        strncpy(m_stationName, stationName, sizeof(m_stationName) - 1);
        m_stationName[sizeof(m_stationName) - 1] = '\0';
    }
    m_overlay = Overlay::PresetSaved;
    m_overlayValue = presetNum;
    m_overlayUntil = millis() + 2000;
    m_dirty = true;
}

void DisplayManager::setWifi(bool connected) {
    if (m_wifi != connected) {
        m_wifi = connected;
        m_dirty = true;
    }
}

void DisplayManager::setBufferPercent(uint8_t percent) {
    m_bufferPercent = percent;
}

void DisplayManager::setConnecting(bool connecting) {
    if (m_connecting != connecting) {
        m_connecting = connecting;
        m_dirty = true;
    }
}

void DisplayManager::setStreamTitle(const char* title) {
    const char* safe = title ? title : "";
    if (strncmp(m_streamTitle, safe, sizeof(m_streamTitle) - 1) != 0) {
        strncpy(m_streamTitle, safe, sizeof(m_streamTitle) - 1);
        m_streamTitle[sizeof(m_streamTitle) - 1] = '\0';
        m_icyScrollPx = 0;
        m_icyEndPaused = false;
        m_icyPauseUntilMs = millis() + 1500;
        m_icyLastStepMs = millis();
        m_dirty = true;
    }
}

void DisplayManager::setWeather(bool valid, float temp, uint8_t condition, bool isDay) {
    if (m_weatherValid != valid ||
        (int)roundf(m_weatherTemp) != (int)roundf(temp) ||
        m_weatherCondition != condition ||
        m_weatherIsDay != isDay) {
        m_weatherValid = valid;
        m_weatherTemp = temp;
        m_weatherCondition = condition;
        m_weatherIsDay = isDay;
        m_dirty = true;
    }
}

void DisplayManager::setWeatherYecla(bool valid, float temp, uint8_t condition, bool isDay) {
    if (m_weatherYeclaValid != valid ||
        (int)roundf(m_weatherYeclaTemp) != (int)roundf(temp) ||
        m_weatherYeclaCondition != condition ||
        m_weatherYeclaIsDay != isDay) {
        m_weatherYeclaValid = valid;
        m_weatherYeclaTemp = temp;
        m_weatherYeclaCondition = condition;
        m_weatherYeclaIsDay = isDay;
        m_dirty = true;
    }
}

void DisplayManager::setSunTimes(int vigoSunriseMin, int vigoSunsetMin, int yeclaSunriseMin, int yeclaSunsetMin) {
    if (m_vigoSunriseMin != vigoSunriseMin || m_vigoSunsetMin != vigoSunsetMin) {
        m_vigoSunriseMin = vigoSunriseMin;
        m_vigoSunsetMin = vigoSunsetMin;
        m_dirty = true;
    }
    if (yeclaSunriseMin > 0 && yeclaSunsetMin > 0 &&
        (m_yeclaSunriseMin != yeclaSunriseMin || m_yeclaSunsetMin != yeclaSunsetMin)) {
        m_yeclaSunriseMin = yeclaSunriseMin;
        m_yeclaSunsetMin = yeclaSunsetMin;
        m_dirty = true;
    }
}

void DisplayManager::showStandby() {
    m_overlay = Overlay::None;
    uint32_t now = millis();
    if (!m_standby) {
        m_standby = true;
        m_inNightPowerSave = false;
        m_nightPeekUntilMs = 0;
        m_carouselStep = 0;
        m_activeView = StandbyView::Clock;
        m_viewStartedMs = now;
        m_manualHoldUntilMs = 0;
        m_lastMin = -1;
        m_appliedContrast = -1;
        if (m_present) {
            m_disp.setPowerSave(0);
        }
        m_dirty = true;
        drawStandby(now);
    } else if (m_dirty) {
        drawStandby(now);
    }
}

void DisplayManager::wake() {
    if (m_standby) {
        m_standby = false;
        m_overlay = Overlay::None;
        m_inNightPowerSave = false;
        m_nightPeekUntilMs = 0;
        m_appliedContrast = -1;
        if (m_present) {
            m_disp.setPowerSave(0);
        }
        m_disp.setFontPosBaseline();
        m_dirty = true;
    }
}

void DisplayManager::standbyNavigate(int8_t delta) {
    if (!m_standby || !m_present) return;

    struct tm ti;
    bool hasTime = getLocalTime(&ti, 0);
    bool hasDaily = hasTime && m_daily && m_daily->hasContentForDate(ti);
    uint8_t viewCount = hasDaily ? 3 : 2;

    int8_t cur = (int8_t)m_activeView;
    if (cur >= (int8_t)viewCount) cur = 0;
    int8_t next = (int8_t)((cur + delta + viewCount) % viewCount);
    m_activeView = (StandbyView)next;

    // Alinear paso del carrusel automático con la vista elegida
    switch (m_activeView) {
        case StandbyView::Clock:    m_carouselStep = 0; break;
        case StandbyView::Weather:  m_carouselStep = 1; break;
        case StandbyView::Daily:
            m_carouselStep = 4;
            m_dailyTurn++;
            break;
    }

    uint32_t now = millis();
    m_viewStartedMs = now;
    m_manualHoldUntilMs = now + STANDBY_MANUAL_HOLD_MS;
    m_dirty = true;
}

void DisplayManager::triggerNightPeek() {
    if (!m_standby || !m_present) return;
    if (!m_inNightPowerSave) return;

    uint32_t now = millis();
    m_nightPeekUntilMs = now + STANDBY_NIGHT_PEEK_MS;
    m_disp.setPowerSave(0);
    m_appliedContrast = 10;
    m_disp.setContrast(10);
    m_dirty = true;
}

void DisplayManager::applyAdaptiveContrast(const struct tm& ti, bool isStandby, bool isPeek) {
    uint8_t target = 180;
    if (isPeek) {
        target = 10;
    } else {
        int curMin = ti.tm_hour * 60 + ti.tm_min;
        bool isDaySolar = (curMin >= m_vigoSunriseMin && curMin < m_vigoSunsetMin);
        if (isStandby) {
            target = isDaySolar ? 70 : 18;
        } else {
            target = isDaySolar ? 180 : 60;
        }
    }
    if (m_appliedContrast != (int16_t)target) {
        m_appliedContrast = target;
        m_disp.setContrast(target);
    }
}

void DisplayManager::getPixelShift(int8_t& dx, int8_t& dy, bool compact) const {
    static const int8_t kShiftX[8] = {0,  1,  2,  1,  0, -1, -2, -1};
    static const int8_t kShiftY[8] = {0, -1,  0,  1,  2,  1,  0, -1};
    uint8_t p = m_shiftPhase & 7;
    if (compact) {
        // Calendario 3B: limitado a ±1 px para garantizar cero recorte
        dx = (kShiftX[p] > 0) ? 1 : ((kShiftX[p] < 0) ? -1 : 0);
        dy = (kShiftY[p] > 0) ? 1 : ((kShiftY[p] < 0) ? -1 : 0);
    } else {
        dx = kShiftX[p];
        dy = kShiftY[p];
    }
}

void DisplayManager::drawNavArrows(int16_t y) {
    // Pequeñas flechas 3x5 px en los extremos laterales (< izquierda, > derecha)
    // Izquierda (X=1..3, Y=y..y+4)
    m_disp.drawPixel(3, y);
    m_disp.drawPixel(2, y + 1);
    m_disp.drawPixel(1, y + 2);
    m_disp.drawPixel(2, y + 3);
    m_disp.drawPixel(3, y + 4);

    // Derecha (X=124..126, Y=y..y+4)
    m_disp.drawPixel(124, y);
    m_disp.drawPixel(125, y + 1);
    m_disp.drawPixel(126, y + 2);
    m_disp.drawPixel(125, y + 3);
    m_disp.drawPixel(124, y + 4);
}

void DisplayManager::drawDottedHLine(int16_t x, int16_t y, int16_t w) {
    for (int16_t i = 0; i < w; i += 2) {
        m_disp.drawPixel(x + i, y);
    }
}

void DisplayManager::drawDottedVLine(int16_t x, int16_t y, int16_t h) {
    for (int16_t i = 0; i < h; i += 2) {
        m_disp.drawPixel(x, y + i);
    }
}

void DisplayManager::update(uint32_t now) {
    if (!m_present) return;

    if (m_standby) {
        drawStandby(now);
        return;
    }

    if (now - m_lastClockCheckMs >= 1000) {
        m_lastClockCheckMs = now;
        struct tm ti;
        if (getLocalTime(&ti, 0)) {
            applyAdaptiveContrast(ti, false, false);
            if (ti.tm_min != m_lastMin) {
                m_lastMin = ti.tm_min;
                m_dirty = true;
            }
        }
    }

    if (m_overlay != Overlay::None && now >= m_overlayUntil) {
        m_overlay = Overlay::None;
        m_dirty = true;
    }

    // Marquee ICY suave (~20 fps) solo cuando hay texto largo y no hay overlay activo
    if (m_overlay == Overlay::None && !m_connecting && m_streamTitle[0] != '\0') {
        bool isQrPrompt = m_qrReady && (strstr(m_streamTitle, "Escanea QR") != nullptr);
        if (!isQrPrompt) {
            m_disp.setFont(u8g2_font_6x12_tf);
            int16_t tw = m_disp.getUTF8Width(m_streamTitle);
            int16_t maxW = m_qrReady ? 52 : 114;
            if (tw > maxW && now >= m_icyPauseUntilMs && (now - m_icyLastStepMs) >= 45) {
                m_icyLastStepMs = now;
                if (m_icyEndPaused) {
                    m_icyScrollPx = 0;
                    m_icyEndPaused = false;
                    m_icyPauseUntilMs = now + 1500;
                } else {
                    m_icyScrollPx++;
                    if (m_icyScrollPx >= (tw - maxW)) {
                        m_icyScrollPx = tw - maxW;
                        m_icyEndPaused = true;
                        m_icyPauseUntilMs = now + 1300;
                    }
                }
                m_dirty = true;
            }
        }
    }

    if (m_dirty) {
        if (m_overlay == Overlay::Volume && (now - m_lastVolDrawMs) < 40) {
            return;
        }
        drawPlayback(now);
        m_dirty = false;
    }
}

// =========================================================================
//  MODO STANDBY v3 (Carrusel 6 pasos + 4 vistas + flechas + anti-burn-in)
// =========================================================================

void DisplayManager::drawStandby(uint32_t nowMs) {
    struct tm ti;
    if (!getLocalTime(&ti, 0)) {
        if (m_dirty) {
            m_dirty = false;
            m_disp.clearBuffer();
            m_disp.setFont(u8g2_font_6x12_tf);
            const char* msg = "Sincronizando hora...";
            int16_t mw = m_disp.getUTF8Width(msg);
            m_disp.drawUTF8((128 - mw) / 2, 36, msg);
            m_disp.sendBuffer();
        }
        return;
    }

    // Apagado nocturno 01:00 - 06:00 con ojeada de 12 s al pulsar cruceta
    bool isNightHour = (ti.tm_hour >= 1 && ti.tm_hour < 6);
    if (isNightHour) {
        if (!m_inNightPowerSave) {
            m_inNightPowerSave = true;
            m_nightPeekUntilMs = 0;
            m_disp.setPowerSave(1);
            Serial.printf("[standby] Apagado nocturno (01:00-06:00), hora %02d:%02d\n",
                          ti.tm_hour, ti.tm_min);
            return;
        }
        if (m_nightPeekUntilMs != 0) {
            if (nowMs >= m_nightPeekUntilMs) {
                m_nightPeekUntilMs = 0;
                m_disp.setPowerSave(1);
                return;
            }
            applyAdaptiveContrast(ti, true, true);
            if (m_dirty || ti.tm_min != m_lastMin) {
                m_dirty = false;
                m_lastMin = ti.tm_min;
                drawStandbyView(StandbyView::Clock, ti, false);
            }
        }
        return;
    } else if (m_inNightPowerSave) {
        m_inNightPowerSave = false;
        m_nightPeekUntilMs = 0;
        m_disp.setPowerSave(0);
        m_appliedContrast = -1;
        m_dirty = true;
        Serial.printf("[standby] Fin apagado nocturno, hora %02d:%02d\n", ti.tm_hour, ti.tm_min);
    }

    applyAdaptiveContrast(ti, true, false);

    // Carrusel automático de 5 pasos: Hora -> Clima -> Hora -> Clima -> Diario
    static const StandbyView kSteps[5] = {
        StandbyView::Clock,
        StandbyView::Weather,
        StandbyView::Clock,
        StandbyView::Weather,
        StandbyView::Daily,
    };
    static const uint32_t kDurs[5] = {
        STANDBY_DUR_CLOCK_MS,
        STANDBY_DUR_WEATHER_MS,
        STANDBY_DUR_CLOCK_MS,
        STANDBY_DUR_WEATHER_MS,
        STANDBY_DUR_DAILY_MS,
    };

    bool inManualHold = (m_manualHoldUntilMs != 0 && nowMs < m_manualHoldUntilMs);
    if (!inManualHold) {
        m_manualHoldUntilMs = 0;
        uint32_t dur = kDurs[m_carouselStep % 5];
        if (nowMs - m_viewStartedMs >= dur) {
            uint8_t nextStep = (uint8_t)((m_carouselStep + 1) % 5);
            if (nextStep == 4 && (!m_daily || !m_daily->hasContentForDate(ti))) {
                nextStep = 0;
            }
            if (nextStep == 0) {
                m_shiftPhase = (uint8_t)((m_shiftPhase + 1) & 7);
            }
            m_carouselStep = nextStep;
            m_activeView = kSteps[m_carouselStep];
            if (m_activeView == StandbyView::Daily) {
                m_dailyTurn++;
            }
            m_viewStartedMs = nowMs;
            m_dirty = true;
        }
    }

    if (ti.tm_min != m_lastMin) {
        m_lastMin = ti.tm_min;
        m_dirty = true;
    }

    if (m_dirty) {
        m_dirty = false;
        drawStandbyView(m_activeView, ti, true);
    }
}

void DisplayManager::drawStandbyView(StandbyView view, const struct tm& ti, bool showArrows) {
    m_disp.clearBuffer();
    int8_t dx = 0, dy = 0;
    getPixelShift(dx, dy, false);

    switch (view) {
        case StandbyView::Clock:
            drawStandbyClock(ti, dx, dy, showArrows);
            break;
        case StandbyView::Weather:
            drawStandbyWeather(ti, dx, dy, showArrows);
            break;
        case StandbyView::Daily:
            drawStandbyDaily(ti, dx, dy, showArrows);
            break;
    }

    m_disp.setFontPosBaseline();
    m_disp.sendBuffer();
}

void DisplayManager::drawStandbyClock(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows) {
    // 1B sin barra solar: fecha izda + clima rápido Vigo dcha + reloj protagonista
    m_disp.setFontPosBaseline();
    m_disp.setFont(u8g2_font_6x12_tf);

    char dateBuf[20];
    snprintf(dateBuf, sizeof(dateBuf), "%s %d %s",
             DOW_SHORT_ES[ti.tm_wday % 7], ti.tm_mday, MON_SHORT_ES[ti.tm_mon % 12]);
    m_disp.drawUTF8(3 + dx, 11 + dy, dateBuf);

    // Clima rápido de Vigo arriba derecha
    char tempBuf[12];
    if (m_weatherValid) {
        snprintf(tempBuf, sizeof(tempBuf), "%d°C", (int)roundf(m_weatherTemp));
    } else {
        snprintf(tempBuf, sizeof(tempBuf), "--°C");
    }
    int16_t tw = m_disp.getUTF8Width(tempBuf);
    int16_t tempX = 125 - tw + dx;
    m_disp.drawUTF8(tempX, 11 + dy, tempBuf);
    if (m_weatherValid) {
        drawWeatherIcon12(tempX - 15, 1 + dy, m_weatherCondition, !m_weatherIsDay);
    }

    // Separador punteado sutil
    drawDottedHLine(4 + dx, 15 + dy, 120);

    // Hora digital protagonista centrada verticalmente
    char timeBuf[8];
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", ti.tm_hour, ti.tm_min);
    m_disp.setFont(u8g2_font_logisoso34_tn);
    int16_t clockW = m_disp.getStrWidth(timeBuf);
    int16_t clockX = (128 - clockW) / 2 + dx;
    m_disp.drawStr(clockX, 56 + dy, timeBuf);

    // Flechas laterales en zona MEDIA (Y=36)
    if (showArrows) {
        drawNavArrows(36);
    }
}

void DisplayManager::drawStandbyWeather(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows) {
    (void)ti;
    // 2A dual Vigo / Yecla sin descriptor textual: iconos grandes 24x20 + temperatura hero 18 px
    auto drawCityCol = [&](int16_t centerX, const char* city,
                           bool valid, float temp, uint8_t cond, bool isDay) {
        // Cabecera limpia con subrayado fino (sin bloques sólidos)
        m_disp.setFont(u8g2_font_7x14B_tf);
        int16_t cw = m_disp.getUTF8Width(city);
        int16_t cx = centerX - cw / 2 + dx;
        m_disp.drawUTF8(cx, 11 + dy, city);
        m_disp.drawHLine(centerX - 22 + dx, 13 + dy, 44);

        // Icono grande 24x20 de contorno limpio
        drawWeatherIcon24(centerX - 12 + dx, 17 + dy, valid ? cond : 0, !isDay);

        // Temperatura protagonista (18 px bold; auto-ajuste a 14 px si supera 54 px, p. ej. -12°C)
        char tBuf[12];
        if (valid) {
            snprintf(tBuf, sizeof(tBuf), "%d°C", (int)roundf(temp));
        } else {
            snprintf(tBuf, sizeof(tBuf), "--°C");
        }
        m_disp.setFont(u8g2_font_helvB18_tf);
        int16_t tw = m_disp.getUTF8Width(tBuf);
        if (tw > 54) {
            m_disp.setFont(u8g2_font_helvB14_tf);
            tw = m_disp.getUTF8Width(tBuf);
        }
        m_disp.drawUTF8(centerX - tw / 2 + dx, 59 + dy, tBuf);
    };

    drawCityCol(33, "VIGO",  m_weatherValid,      m_weatherTemp,      m_weatherCondition,      m_weatherIsDay);
    drawCityCol(95, "YECLA", m_weatherYeclaValid, m_weatherYeclaTemp, m_weatherYeclaCondition, m_weatherYeclaIsDay);
    drawDottedVLine(64 + dx, 4 + dy, 56);

    // Flechas laterales en zona MEDIA (Y=25, a la altura de los iconos, lejos de las cifras grandes)
    if (showArrows) {
        drawNavArrows(25);
    }
}

void DisplayManager::drawStandbyDaily(const struct tm& ti, int8_t dx, int8_t dy, bool showArrows) {
    // Cabecera SIN etiqueta de categoría: solo la fecha centrada + línea fina
    char hdr[28];
    snprintf(hdr, sizeof(hdr), "%d %s", ti.tm_mday, MON_FULL_ES[ti.tm_mon % 12]);
    m_disp.setFont(u8g2_font_6x12_tf);
    int16_t hw = m_disp.getUTF8Width(hdr);
    m_disp.drawUTF8((128 - hw) / 2 + dx, 11 + dy, hdr);
    m_disp.drawHLine(8 + dx, 14 + dy, 112);

    // Área útil segura (márgenes respecto a cabecera, bordes y flechas laterales con pixel-shift)
    const int16_t centerX   = 64 + dx;
    const int16_t safeMaxW  = 108;
    const int16_t bodyTop   = 18 + dy;
    const int16_t bodyBot   = 60 + dy;

    DailyCardData card;
    bool ok = (m_daily && m_daily->getCardForTurn(ti, m_dailyTurn, card));
    if (!ok || !card.valid) {
        drawAutoFitCenteredText("Sin contenido hoy", centerX, bodyTop, bodyBot, safeMaxW, 2, false);
    } else if (card.isEvent) {
        // Sin recuadro: texto centrado, multilínea y tamaño automático maximizando legibilidad
        if (card.title[0] != '\0' && card.text[0] != '\0') {
            drawAutoFitCenteredText(card.title, centerX, bodyTop, 38 + dy, safeMaxW, 2, true);
            drawAutoFitCenteredText(card.text,  centerX, 40 + dy, bodyBot, safeMaxW, 2, false);
        } else {
            const char* msg = (card.title[0] != '\0') ? card.title : card.text;
            drawAutoFitCenteredText(msg, centerX, bodyTop, bodyBot, safeMaxW, 3, true);
        }
    } else {
        // Refrán o efeméride: centrado, multilínea y tamaño automático
        drawAutoFitCenteredText(card.text, centerX, bodyTop, bodyBot, safeMaxW, 4, false);
    }

    // Flechas laterales en zona MEDIA-INFERIOR (Y=42)
    if (showArrows) {
        drawNavArrows(42);
    }
}

// =========================================================================
//  MODO REPRODUCCIÓN v3 (Propuesta B Hi-Fi Dial + ICY + Overlays)
// =========================================================================

void DisplayManager::drawPlayback(uint32_t nowMs) {
    m_disp.clearBuffer();
    m_disp.setFontPosBaseline();

    if (m_overlay == Overlay::Volume) {
        drawVolumeOverlay(m_overlayValue);
        m_disp.sendBuffer();
        m_lastVolDrawMs = nowMs;
        return;
    }
    if (m_overlay == Overlay::PresetSaved) {
        drawPresetSavedOverlay(m_overlayValue);
        m_disp.sendBuffer();
        return;
    }

    struct tm ti;
    bool hasTime = getLocalTime(&ti, 0);
    if (m_qrReady) {
        // Contraste alto para que cualquier cámara enfoque el QR incluso de noche
        if (m_appliedContrast < 160) {
            m_appliedContrast = 180;
            m_disp.setContrast(180);
        }
        drawPlaybackQr(nowMs, hasTime ? &ti : nullptr);
        m_disp.sendBuffer();
        return;
    }

    if (hasTime) {
        applyAdaptiveContrast(ti, false, false);
    }

    drawPlaybackHeader(hasTime ? &ti : nullptr);

    // Zona protagonista para nombre completo de emisora [Y=15..49]
    drawStationNameBalanced(m_stationName, 15, 49, 124);

    // Zona inferior [Y=50..63]: Conectando -> Ticker ICY -> Dial dinámico
    if (m_connecting) {
        drawDottedHLine(2, 50, 124);
        m_disp.setFont(u8g2_font_6x10_tf);
        const char* msg = "Conectando...";
        m_disp.drawUTF8((128 - m_disp.getUTF8Width(msg)) / 2, 61, msg);
    } else if (m_streamTitle[0] != '\0') {
        drawIcyTicker(nowMs);
    } else {
        drawDynamicDial();
    }

    m_disp.sendBuffer();
}

void DisplayManager::drawPlaybackQr(uint32_t nowMs, const struct tm* ti) {
    (void)ti;
    // Mitad izquierda (0..63, 64x64 px): QR siempre visible sobre fondo blanco
    m_disp.setDrawColor(1);
    m_disp.drawBox(0, 0, 64, 64);

    int16_t qrPx = (int16_t)m_qrSize * 2;
    int16_t pad = (64 - qrPx) / 2;
    int8_t sdx = 0, sdy = 0;
    if (pad >= 6) {
        // Suave pixel-shift orbital cada 2 min manteniendo >=5 px de margen blanco
        static const int8_t kQrShiftX[8] = {0, 1, 2, 1, 0, -1, -2, -1};
        static const int8_t kQrShiftY[8] = {0, -1, 0, 1, 2, 1, 0, -1};
        uint8_t ph = (uint8_t)((nowMs / 120000UL) & 7U);
        sdx = kQrShiftX[ph];
        sdy = kQrShiftY[ph];
    }

    int16_t ox = pad + sdx;
    int16_t oy = pad + sdy;
    m_disp.setDrawColor(0);
    for (uint8_t y = 0; y < m_qrSize; ++y) {
        for (uint8_t x = 0; x < m_qrSize; ++x) {
            if (getQrModule(x, y)) {
                m_disp.drawBox(ox + (int16_t)x * 2, oy + (int16_t)y * 2, 2, 2);
            }
        }
    }
    m_disp.setDrawColor(1);

    // Mitad derecha (66..127, 62x64 px): cabecera + nombre + ICY o aviso de escaneo
    const int16_t rx = 66;
    const int16_t rw = 62;
    const int16_t rCenter = rx + rw / 2;

    if (!m_wifi) {
        m_disp.setFont(u8g2_font_6x10_tf);
        const char* nw = "Sin Wi-Fi";
        m_disp.drawUTF8(rCenter - m_disp.getUTF8Width(nw) / 2, 10, nw);
    } else {
        m_disp.drawTriangle(rx + 1, 3, rx + 1, 9, rx + 5, 6);
        char idxBuf[12];
        snprintf(idxBuf, sizeof(idxBuf), "%02u/%02u",
                 (unsigned)(m_stationIndex + 1), (unsigned)m_stationCount);
        m_disp.setFont(u8g2_font_6x10_tf);
        m_disp.drawStr(rx + 9, 10, idxBuf);
    }
    m_disp.drawHLine(rx, 13, rw);

    // Nombre de la emisora centrado en 1-2 líneas
    m_disp.setFont(u8g2_font_helvB10_tf);
    if (m_disp.getUTF8Width(m_stationName) <= rw) {
        m_disp.drawUTF8(rCenter - m_disp.getUTF8Width(m_stationName) / 2, 30, m_stationName);
    } else {
        m_disp.setFont(u8g2_font_6x12_tf);
        drawWrappedUtf8Lines(m_stationName, rCenter, 26, 12, rw, 2);
    }

    drawDottedHLine(rx, 42, rw);

    bool isQrPrompt = (m_streamTitle[0] == '\0') || (strstr(m_streamTitle, "Escanea QR") != nullptr);
    if (m_connecting) {
        m_disp.setFont(u8g2_font_6x10_tf);
        const char* msg = "Conectando";
        m_disp.drawUTF8(rCenter - m_disp.getUTF8Width(msg) / 2, 57, msg);
    } else if (!isQrPrompt) {
        m_disp.drawXBMP(rx, 52, 7, 8, ICON_NOTE_7X8);
        m_disp.setFont(u8g2_font_6x12_tf);
        int16_t tw = m_disp.getUTF8Width(m_streamTitle);
        const int16_t clipX = rx + 10;
        const int16_t clipW = 128 - clipX;
        m_disp.setClipWindow(clipX, 46, 128, 63);
        int16_t drawX = (tw <= clipW) ? clipX : (clipX - m_icyScrollPx);
        m_disp.drawUTF8(drawX, 60, m_streamTitle);
        m_disp.setMaxClipWindow();
    } else {
        m_disp.setFont(u8g2_font_6x10_tf);
        const char* l1 = "Escanea QR";
        const char* l2 = "para elegir";
        m_disp.drawUTF8(rCenter - m_disp.getUTF8Width(l1) / 2, 52, l1);
        m_disp.drawUTF8(rCenter - m_disp.getUTF8Width(l2) / 2, 62, l2);
    }
}

void DisplayManager::drawPlaybackHeader(const struct tm* ti) {
    // Triángulo Play (4x7) + índice limpio (sin P1..P5)
    m_disp.drawTriangle(2, 3, 2, 9, 6, 6);

    char idxBuf[12];
    snprintf(idxBuf, sizeof(idxBuf), "%02u/%02u",
             (unsigned)(m_stationIndex + 1), (unsigned)m_stationCount);
    m_disp.setFont(u8g2_font_6x12_tf);
    m_disp.drawStr(10, 10, idxBuf);

    // Derecha: hora o alerta Sin Wi-Fi
    if (!m_wifi) {
        m_disp.setFont(u8g2_font_6x10_tf);
        const char* nw = "Sin Wi-Fi";
        int16_t w = m_disp.getUTF8Width(nw);
        m_disp.drawUTF8(126 - w, 10, nw);
    } else if (ti) {
        char timeBuf[8];
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", ti->tm_hour, ti->tm_min);
        int16_t tw = m_disp.getStrWidth(timeBuf);
        m_disp.drawStr(126 - tw, 10, timeBuf);
    }

    m_disp.drawHLine(0, 13, 128);
}

void DisplayManager::drawStationNameBalanced(const char* text, int16_t topY, int16_t bottomY, int16_t maxW) {
    if (!text || text[0] == '\0') return;

    int16_t midY = (topY + bottomY) / 2;

    // 1. Intentar 1 línea hero con helvB14_tf
    m_disp.setFont(u8g2_font_helvB14_tf);
    int16_t w = m_disp.getUTF8Width(text);
    if (w <= maxW) {
        m_disp.drawUTF8((128 - w) / 2, midY + 6, text);
        return;
    }

    // 2. Intentar 1 línea con helvB12_tf
    m_disp.setFont(u8g2_font_helvB12_tf);
    w = m_disp.getUTF8Width(text);
    if (w <= maxW) {
        m_disp.drawUTF8((128 - w) / 2, midY + 5, text);
        return;
    }

    // 3. Dividir en 2 líneas balanceadas minimizando max(w1, w2)
    auto tryTwoLines = [&](const uint8_t* font, int16_t lineGap, int16_t ascentHalf) -> bool {
        m_disp.setFont(font);
        size_t len = strlen(text);
        int16_t bestMaxW = 32767;
        int bestSplit = -1;

        for (size_t i = 0; i < len; ++i) {
            if (text[i] != ' ') continue;
            char l1[48], l2[48];
            size_t len1 = i < sizeof(l1) - 1 ? i : sizeof(l1) - 1;
            memcpy(l1, text, len1);
            l1[len1] = '\0';
            strncpy(l2, text + i + 1, sizeof(l2) - 1);
            l2[sizeof(l2) - 1] = '\0';

            int16_t w1 = m_disp.getUTF8Width(l1);
            int16_t w2 = m_disp.getUTF8Width(l2);
            int16_t mx = (w1 > w2) ? w1 : w2;
            if (mx < bestMaxW) {
                bestMaxW = mx;
                bestSplit = (int)i;
            }
        }

        if (bestSplit > 0 && bestMaxW <= maxW) {
            char l1[48], l2[48];
            size_t len1 = (size_t)bestSplit < sizeof(l1) - 1 ? (size_t)bestSplit : sizeof(l1) - 1;
            memcpy(l1, text, len1);
            l1[len1] = '\0';
            strncpy(l2, text + bestSplit + 1, sizeof(l2) - 1);
            l2[sizeof(l2) - 1] = '\0';

            int16_t w1 = m_disp.getUTF8Width(l1);
            int16_t w2 = m_disp.getUTF8Width(l2);
            int16_t y1 = midY - lineGap / 2 + ascentHalf;
            int16_t y2 = y1 + lineGap;
            m_disp.drawUTF8((128 - w1) / 2, y1, l1);
            m_disp.drawUTF8((128 - w2) / 2, y2, l2);
            return true;
        }
        return false;
    };

    if (tryTwoLines(u8g2_font_helvB12_tf, 15, 4)) return;
    if (tryTwoLines(u8g2_font_helvB10_tf, 13, 4)) return;

    // Respaldo absoluto para nombres atípicos muy largos sin espacios
    m_disp.setFont(u8g2_font_6x12_tf);
    drawWrappedUtf8Lines(text, 64, topY + 14, 13, maxW, 2);
}

void DisplayManager::drawDynamicDial() {
    const int16_t baseY = 61;
    const int16_t leftX = 4;
    const int16_t rightX = 123;
    const int16_t span = rightX - leftX;

    m_disp.drawHLine(leftX, baseY, span + 1);

    uint8_t count = (m_stationCount > 0) ? m_stationCount : 1;
    uint8_t idx = (m_stationIndex < count) ? m_stationIndex : 0;

    for (uint8_t i = 0; i < count; ++i) {
        int16_t x = (count == 1)
                        ? (leftX + span / 2)
                        : (int16_t)(leftX + ((int32_t)i * span + (count - 1) / 2) / (count - 1));
        if (i == idx) {
            // Aguja protagonista 3 px de ancho
            m_disp.drawBox(x - 1, baseY - 9, 3, 9);
            m_disp.drawPixel(x, baseY - 10);
        } else {
            int16_t h = (i % 5 == 0) ? 5 : 3;
            m_disp.drawVLine(x, baseY - h, h);
        }
    }
}

void DisplayManager::drawIcyTicker(uint32_t nowMs) {
    (void)nowMs;
    drawDottedHLine(2, 50, 124);
    m_disp.drawXBMP(2, 54, 7, 8, ICON_NOTE_7X8);

    m_disp.setFont(u8g2_font_6x12_tf);
    int16_t tw = m_disp.getUTF8Width(m_streamTitle);
    const int16_t clipX = 12;
    const int16_t clipW = 114;

    m_disp.setClipWindow(clipX, 51, clipX + clipW, 63);
    int16_t drawX = (tw <= clipW) ? clipX : (clipX - m_icyScrollPx);
    m_disp.drawUTF8(drawX, 62, m_streamTitle);
    m_disp.setMaxClipWindow();
}

void DisplayManager::drawVolumeOverlay(uint8_t vol) {
    // Cabecera Hi-Fi limpia (sin % redundante)
    m_disp.drawXBMP(3, 2, 8, 8, ICON_SPK_8X8);
    m_disp.setFont(u8g2_font_6x12_tf);
    m_disp.drawStr(14, 10, "VOLUMEN");
    m_disp.drawHLine(0, 13, 128);

    // Cifra protagonista 14 /21
    char mainNum[8], denom[8];
    snprintf(mainNum, sizeof(mainNum), "%u", (unsigned)vol);
    snprintf(denom, sizeof(denom), " /%u", (unsigned)VOLUME_STEPS);

    m_disp.setFont(u8g2_font_helvB14_tf);
    int16_t wMain = m_disp.getStrWidth(mainNum);
    m_disp.setFont(u8g2_font_6x12_tf);
    int16_t wDen = m_disp.getStrWidth(denom);
    int16_t startX = (128 - (wMain + wDen)) / 2;

    m_disp.setFont(u8g2_font_helvB14_tf);
    m_disp.drawStr(startX, 34, mainNum);
    m_disp.setFont(u8g2_font_6x12_tf);
    m_disp.drawStr(startX + wMain, 34, denom);

    // Barra segmentada de 21 bloques exactos (21 * 5 px + 1 px borde = 107 px)
    const int16_t frameW = VOLUME_STEPS * 5 + 5;
    const int16_t frameX = (128 - frameW) / 2;
    const int16_t frameY = 41;
    const int16_t frameH = 14;
    m_disp.drawFrame(frameX, frameY, frameW, frameH);

    for (uint8_t i = 0; i < VOLUME_STEPS; ++i) {
        int16_t bx = frameX + 3 + i * 5;
        if (i < vol) {
            m_disp.drawBox(bx, frameY + 2, 3, frameH - 4);
        } else {
            m_disp.drawPixel(bx + 1, frameY + frameH / 2);
        }
    }

    // 5 marcas de escala Hi-Fi debajo
    for (uint8_t k = 0; k < 5; ++k) {
        int16_t tx = frameX + 4 + (int16_t)((int32_t)k * (frameW - 9) / 4);
        m_disp.drawVLine(tx, frameY + frameH + 2, 3);
    }
}

void DisplayManager::drawPresetSavedOverlay(uint8_t presetNum) {
    m_disp.drawRFrame(1, 1, 126, 62, 3);

    char title[24];
    snprintf(title, sizeof(title), "MEMORIA %u GUARDADA", (unsigned)presetNum);
    m_disp.setFont(u8g2_font_6x10_tf);
    int16_t tw = m_disp.getUTF8Width(title);
    int16_t totalW = 9 + tw;
    int16_t sx = (128 - totalW) / 2;
    m_disp.drawXBMP(sx, 5, 7, 7, ICON_STAR_7X7);
    m_disp.drawUTF8(sx + 9, 12, title);
    m_disp.drawHLine(3, 16, 122);

    // Nombre completo de la emisora sin truncar
    drawStationNameBalanced(m_stationName, 19, 60, 118);
}

// =========================================================================
//  ICONOS 1-BIT DE CONTORNO Y UTILIDADES UTF-8
// =========================================================================

void DisplayManager::drawWeatherIcon24(int16_t x, int16_t y, uint8_t condition, bool isNight) {
    const uint8_t* icon = ICON24_UNKNOWN;
    switch (condition) {
        case 1: icon = isNight ? ICON24_MOON : ICON24_SUN; break;
        case 2: icon = isNight ? ICON24_PARTLY_NIGHT : ICON24_PARTLY_DAY; break;
        case 3: icon = ICON24_CLOUD; break;
        case 4: icon = ICON24_FOG; break;
        case 5: icon = ICON24_DRIZZLE; break;
        case 6: icon = ICON24_RAIN; break;
        case 7: icon = ICON24_HEAVY_RAIN; break;
        case 8: icon = ICON24_STORM; break;
        case 9: icon = ICON24_SNOW; break;
        default: icon = ICON24_UNKNOWN; break;
    }
    m_disp.drawXBMP(x, y, 24, 20, icon);
}

void DisplayManager::drawWeatherIcon12(int16_t x, int16_t y, uint8_t condition, bool isNight) {
    const uint8_t* icon = ICON12_CLOUD;
    switch (condition) {
        case 1: icon = isNight ? ICON12_MOON : ICON12_SUN; break;
        case 2: icon = isNight ? ICON12_PARTLY_NIGHT : ICON12_PARTLY_DAY; break;
        case 3: icon = ICON12_CLOUD; break;
        case 4: icon = ICON12_FOG; break;
        case 5:
        case 6:
        case 7: icon = ICON12_RAIN; break;
        case 8: icon = ICON12_STORM; break;
        case 9: icon = ICON12_SNOW; break;
        default: return;
    }
    m_disp.drawXBMP(x, y, 12, 12, icon);
}

void DisplayManager::drawWrappedUtf8Lines(const char* text, int16_t centerX, int16_t startY,
                                          int16_t lineH, int16_t maxW, uint8_t maxLines) {
    if (!text || text[0] == '\0' || maxLines == 0) return;
    if (maxLines > 4) maxLines = 4;

    char src[128];
    strncpy(src, text, sizeof(src) - 1);
    src[sizeof(src) - 1] = '\0';

    char lines[4][80] = {{0}};
    uint8_t nLines = 0;
    bool truncated = false;

    char* tok = strtok(src, " ");
    while (tok != nullptr) {
        if (nLines == 0) {
            strncpy(lines[0], tok, sizeof(lines[0]) - 1);
            nLines = 1;
        } else {
            char cand[80];
            snprintf(cand, sizeof(cand), "%s %s", lines[nLines - 1], tok);
            if (m_disp.getUTF8Width(cand) <= maxW) {
                strncpy(lines[nLines - 1], cand, sizeof(lines[nLines - 1]) - 1);
            } else if (nLines < maxLines) {
                strncpy(lines[nLines], tok, sizeof(lines[nLines]) - 1);
                nLines++;
            } else {
                truncated = true;
                break;
            }
        }
        tok = strtok(nullptr, " ");
    }

    if (nLines == 0) return;

    if (truncated) {
        char* last = lines[nLines - 1];
        size_t l = strlen(last);
        while (l > 0) {
            char cand[84];
            snprintf(cand, sizeof(cand), "%s...", last);
            if (m_disp.getUTF8Width(cand) <= maxW) {
                strncpy(last, cand, sizeof(lines[0]) - 1);
                break;
            }
            // Retroceder un carácter UTF-8 completo
            do {
                l--;
            } while (l > 0 && ((uint8_t)last[l] & 0xC0) == 0x80);
            last[l] = '\0';
        }
    }

    // Centrar verticalmente cuando hay menos líneas que maxLines
    int16_t yOffset = ((int16_t)(maxLines - nLines) * lineH) / 2;
    for (uint8_t i = 0; i < nLines; ++i) {
        int16_t lw = m_disp.getUTF8Width(lines[i]);
        int16_t x = centerX - lw / 2;
        if (x < 4) x = 4;
        m_disp.drawUTF8(x, startY + yOffset + i * lineH, lines[i]);
    }
}

void DisplayManager::drawAutoFitCenteredText(const char* text, int16_t centerX, int16_t topY,
                                             int16_t bottomY, int16_t maxW, uint8_t maxLines,
                                             bool heroBold) {
    if (!text || text[0] == '\0' || maxLines == 0) return;
    if (maxLines > 4) maxLines = 4;

    const int16_t boxH = bottomY - topY;
    if (boxH <= 0) return;

    struct FontSpec {
        const uint8_t* font;
        int16_t extraGap;
    };

    static const FontSpec kHeroFonts[] = {
        { u8g2_font_helvB18_tf, 2 },
        { u8g2_font_helvB14_tf, 2 },
        { u8g2_font_helvB12_tf, 2 },
        { u8g2_font_helvB10_tf, 2 },
        { u8g2_font_6x12_tf,    1 },
        { u8g2_font_6x10_tf,    0 },
    };
    static const FontSpec kBodyFonts[] = {
        { u8g2_font_helvB12_tf, 2 },
        { u8g2_font_helvB10_tf, 2 },
        { u8g2_font_6x12_tf,    1 },
        { u8g2_font_6x10_tf,    0 },
    };

    const FontSpec* fonts = heroBold ? kHeroFonts : kBodyFonts;
    const size_t fontCount = heroBold ? (sizeof(kHeroFonts) / sizeof(kHeroFonts[0]))
                                      : (sizeof(kBodyFonts) / sizeof(kBodyFonts[0]));

    char lines[4][80];

    auto wrapForCurrentFont = [&](uint8_t& outLines) -> bool {
        outLines = 0;
        // 1. Si cabe en una sola línea, listo
        if (m_disp.getUTF8Width(text) <= maxW) {
            strncpy(lines[0], text, sizeof(lines[0]) - 1);
            lines[0][sizeof(lines[0]) - 1] = '\0';
            outLines = 1;
            return true;
        }
        if (maxLines == 1) return false;

        // 2. Intentar división balanceada en 2 líneas minimizando max(w1, w2)
        {
            size_t len = strlen(text);
            int16_t bestMaxW = 32767;
            int bestSplit = -1;
            for (size_t i = 0; i < len; ++i) {
                if (text[i] != ' ') continue;
                char l1[80], l2[80];
                size_t len1 = (i < sizeof(l1) - 1) ? i : (sizeof(l1) - 1);
                memcpy(l1, text, len1);
                l1[len1] = '\0';
                strncpy(l2, text + i + 1, sizeof(l2) - 1);
                l2[sizeof(l2) - 1] = '\0';

                int16_t w1 = m_disp.getUTF8Width(l1);
                int16_t w2 = m_disp.getUTF8Width(l2);
                int16_t mx = (w1 > w2) ? w1 : w2;
                if (mx < bestMaxW) {
                    bestMaxW = mx;
                    bestSplit = (int)i;
                }
            }
            if (bestSplit > 0 && bestMaxW <= maxW) {
                size_t len1 = ((size_t)bestSplit < sizeof(lines[0]) - 1) ? (size_t)bestSplit
                                                                         : (sizeof(lines[0]) - 1);
                memcpy(lines[0], text, len1);
                lines[0][len1] = '\0';
                strncpy(lines[1], text + bestSplit + 1, sizeof(lines[1]) - 1);
                lines[1][sizeof(lines[1]) - 1] = '\0';
                outLines = 2;
                return true;
            }
        }

        // 3. Ajuste greedy por palabras hasta maxLines (rechaza si alguna palabra no cabe)
        char src[128];
        strncpy(src, text, sizeof(src) - 1);
        src[sizeof(src) - 1] = '\0';

        char* tok = strtok(src, " ");
        while (tok != nullptr) {
            if (m_disp.getUTF8Width(tok) > maxW) {
                return false;
            }
            if (outLines == 0) {
                strncpy(lines[0], tok, sizeof(lines[0]) - 1);
                lines[0][sizeof(lines[0]) - 1] = '\0';
                outLines = 1;
            } else {
                char cand[80];
                snprintf(cand, sizeof(cand), "%s %s", lines[outLines - 1], tok);
                if (m_disp.getUTF8Width(cand) <= maxW) {
                    strncpy(lines[outLines - 1], cand, sizeof(lines[0]) - 1);
                    lines[outLines - 1][sizeof(lines[0]) - 1] = '\0';
                } else if (outLines < maxLines) {
                    strncpy(lines[outLines], tok, sizeof(lines[0]) - 1);
                    lines[outLines][sizeof(lines[0]) - 1] = '\0';
                    outLines++;
                } else {
                    return false;
                }
            }
            tok = strtok(nullptr, " ");
        }
        return (outLines > 0);
    };

    for (size_t fi = 0; fi < fontCount; ++fi) {
        m_disp.setFont(fonts[fi].font);
        int16_t asc  = m_disp.getAscent();
        int16_t desc = -m_disp.getDescent();
        if (desc < 0) desc = 0;
        int16_t lineH = asc + desc + fonts[fi].extraGap;

        uint8_t nLines = 0;
        if (!wrapForCurrentFont(nLines)) continue;

        int16_t totalH = asc + (int16_t)(nLines - 1) * lineH + desc;
        if (totalH > boxH) continue;

        int16_t firstBaselineY = topY + (boxH - totalH) / 2 + asc;
        for (uint8_t i = 0; i < nLines; ++i) {
            int16_t lw = m_disp.getUTF8Width(lines[i]);
            int16_t x = centerX - lw / 2;
            m_disp.drawUTF8(x, firstBaselineY + (int16_t)i * lineH, lines[i]);
        }
        return;
    }

    // Respaldo último recurso con la fuente más pequeña
    m_disp.setFont(u8g2_font_6x10_tf);
    int16_t asc = m_disp.getAscent();
    drawWrappedUtf8Lines(text, centerX, topY + asc, 10, maxW, maxLines);
}

// =========================================================================
//  PANTALLAS DE SISTEMA (OTA / RESCATE / MENSAJES)
// =========================================================================

void DisplayManager::showOtaProgress(unsigned int progress, unsigned int total) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.setPowerSave(0);
        m_disp.setContrast(180);
        m_appliedContrast = 180;
        m_standby = false;
    }
    m_dirty = false;

    uint8_t pct = (total > 0) ? (uint8_t)((progress * 100) / total) : 0;
    if (pct > 100) pct = 100;

    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_6x10_tf);
    const char* title = "ACTUALIZANDO (OTA)";
    int tw = m_disp.getUTF8Width(title);
    m_disp.drawUTF8((128 - tw) / 2, 16, title);

    const uint16_t barW = 104;
    const uint16_t barH = 14;
    int16_t x = (128 - barW) / 2;
    int16_t y = 24;
    m_disp.drawFrame(x, y, barW, barH);

    uint16_t fill = (uint16_t)((uint32_t)pct * (barW - 4) / 100);
    if (fill > 0) {
        m_disp.drawBox(x + 2, y + 2, fill, barH - 4);
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "%u %%", pct);
    m_disp.setFont(u8g2_font_7x14B_tf);
    int pw = m_disp.getStrWidth(buf);
    m_disp.drawStr((128 - pw) / 2, 56, buf);

    m_disp.sendBuffer();
}

void DisplayManager::showOtaSuccess() {
    if (!m_present) return;
    m_dirty = false;
    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tf);
    const char* title = "COMPLETADO";
    int tw = m_disp.getUTF8Width(title);
    m_disp.drawUTF8((128 - tw) / 2, 26, title);

    m_disp.setFont(u8g2_font_6x10_tf);
    const char* sub = "Reiniciando...";
    int sw = m_disp.getUTF8Width(sub);
    m_disp.drawUTF8((128 - sw) / 2, 46, sub);
    m_disp.sendBuffer();
}

void DisplayManager::showOtaError(const char* err) {
    if (!m_present) return;
    m_dirty = false;
    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tf);
    const char* title = "ERROR OTA";
    int tw = m_disp.getUTF8Width(title);
    m_disp.drawUTF8((128 - tw) / 2, 26, title);

    m_disp.setFont(u8g2_font_6x10_tf);
    const char* msg = err ? err : "Fallo de subida";
    int sw = m_disp.getUTF8Width(msg);
    m_disp.drawUTF8((128 - sw) / 2, 46, msg);
    m_disp.sendBuffer();
}

void DisplayManager::showRescueAp(const char* ssid, const char* ip) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.setPowerSave(0);
        m_disp.setContrast(180);
        m_appliedContrast = 180;
        m_standby = false;
    }
    m_dirty = false;

    m_disp.clearBuffer();
    m_disp.drawRFrame(0, 0, 128, 64, 3);
    m_disp.drawBox(2, 2, 124, 15);
    m_disp.setDrawColor(0);
    m_disp.setFont(u8g2_font_6x10_tf);
    const char* hdr = "CONFIGURAR WIFI";
    m_disp.drawUTF8((128 - m_disp.getUTF8Width(hdr)) / 2, 13, hdr);
    m_disp.setDrawColor(1);

    char l1[32];
    snprintf(l1, sizeof(l1), "Red: %s", ssid ? ssid : RESCUE_AP_SSID);
    m_disp.drawUTF8((128 - m_disp.getUTF8Width(l1)) / 2, 33, l1);

    char l2[32];
    snprintf(l2, sizeof(l2), "http://%s", ip ? ip : "192.168.4.1");
    m_disp.drawUTF8((128 - m_disp.getUTF8Width(l2)) / 2, 47, l2);

    const char* l3 = "Pulsa OK para salir";
    m_disp.drawUTF8((128 - m_disp.getUTF8Width(l3)) / 2, 60, l3);
    m_disp.sendBuffer();
}

void DisplayManager::showStatusMessage(const char* title, const char* line1, const char* line2) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.setPowerSave(0);
        m_disp.setContrast(180);
        m_appliedContrast = 180;
        m_standby = false;
    }
    m_dirty = false;

    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tf);
    if (title) {
        m_disp.drawUTF8((128 - m_disp.getUTF8Width(title)) / 2, 20, title);
    }
    m_disp.setFont(u8g2_font_6x10_tf);
    if (line1) {
        m_disp.drawUTF8((128 - m_disp.getUTF8Width(line1)) / 2, 40, line1);
    }
    if (line2) {
        m_disp.drawUTF8((128 - m_disp.getUTF8Width(line2)) / 2, 54, line2);
    }
    m_disp.sendBuffer();
}
