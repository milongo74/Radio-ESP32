#include "DisplayManager.h"

#include "../../include/config.h"

void DisplayManager::begin() {
    Serial.printf("[oled] Configurando OLED SH1106 via Software I2C (SCL=GPIO %d, SDA=GPIO %d)...\n",
                  PIN_OLED_SCL, PIN_OLED_SDA);

    m_present = true;
    m_disp.begin();
    m_disp.setContrast(25);
    m_currentStandbyContrast = 25;
    m_standby = true;
    m_dirty = true;
    m_currentStandbyFace = 0xFF;
    drawStandby(millis());

    Serial.println("[oled] Display iniciado en modo Standby con Software I2C");
}

void DisplayManager::setStationInfo(uint8_t index, uint8_t count, const char* name) {
    m_stationIndex = index;
    m_stationCount = count;
    strncpy(m_stationName, name ? name : "", sizeof(m_stationName) - 1);
    m_stationName[sizeof(m_stationName) - 1] = '\0';
}

void DisplayManager::renderStation(uint8_t index, uint8_t count, const char* name) {
    if (m_standby) {
        wake();
    }
    m_overlay = Overlay::None; // Cancelar cualquier overlay (como volumen) para ver la emisora
    m_volOverlayDrawn = false;
    m_stationIndex = index;
    m_stationCount = count;
    strncpy(m_stationName, name ? name : "", sizeof(m_stationName) - 1);
    m_stationName[sizeof(m_stationName) - 1] = '\0';
    m_dirty = true;
}

void DisplayManager::showVolume(uint8_t vol) {
    if (m_overlay != Overlay::Volume) {
        m_volOverlayDrawn = false;
    }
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
    m_volOverlayDrawn = false;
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
    (void)percent;
}

void DisplayManager::showStandby() {
    m_overlay = Overlay::None;
    m_volOverlayDrawn = false;
    if (!m_standby) {
        m_standby = true;
        if (m_present) {
            m_disp.setPowerSave(0);
            m_disp.setContrast(25);
        }
        m_currentStandbyContrast = 25;
        m_dirty = true;
        m_currentStandbyFace = 0xFF;
        m_inNightPowerSave = false;
        m_lastMin = -1;
        m_lastSec = -1;
        drawStandby(millis());
    } else if (m_dirty) {
        drawStandby(millis());
        m_dirty = false;
    }
}

void DisplayManager::wake() {
    if (m_standby) {
        m_standby = false;
        m_overlay = Overlay::None;
        m_volOverlayDrawn = false;
        m_inNightPowerSave = false;
        if (m_present) {
            m_disp.setPowerSave(0);
            m_disp.setContrast(255);
        }
        m_disp.setFontPosBaseline();
        m_currentStandbyContrast = -1;
        m_dirty = true;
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
            if (ti.tm_min != m_lastMin) {
                m_lastMin = ti.tm_min;
                m_dirty = true;
            }
        }
    }

    if (m_overlay != Overlay::None && now >= m_overlayUntil) {
        m_overlay = Overlay::None;
        m_volOverlayDrawn = false;
        m_dirty = true;
    }

    if (m_dirty) {
        // Durante cambios continuos de volumen, limitar el refresco OLED (~11 fps) para que
        // Software I2C no frene el bucle de botones; el primer paso y el valor final siempre se dibujan.
        if (m_overlay == Overlay::Volume && m_volOverlayDrawn && (now - m_lastVolDrawMs) < 90) {
            return;
        }
        draw();
        m_dirty = false;
    }
}

void DisplayManager::draw() {
    if (m_overlay == Overlay::Volume) {
        m_disp.clearBuffer();
        drawVolumeBar(m_overlayValue);
        if (!m_volOverlayDrawn) {
            m_disp.sendBuffer();
            m_volOverlayDrawn = true;
        } else {
            // Solo enviar la mitad inferior (barra y número: filas de tiles 4..7, Y=32..63)
            m_disp.updateDisplayArea(0, 4, 16, 4);
        }
        m_lastVolDrawMs = millis();
        return;
    }
    if (m_overlay == Overlay::PresetSaved) {
        m_disp.clearBuffer();
        drawPresetSaved(m_overlayValue);
        m_disp.sendBuffer();
        return;
    }

    m_disp.clearBuffer();

    // Encabezado superior: únicamente n/N centrado con línea separadora
    drawStatusLine();

    // Nombre de la emisora centrado verticalmente en [Y=14..43]
    m_disp.setFont(u8g2_font_8x13_tr);
    drawWrappedCentered(m_stationName);

    // Reloj y Clima en dos columnas de igual ancho en la parte inferior [Y=44..63]
    struct tm ti;
    if (getLocalTime(&ti, 0)) {
        char timeBuf[8];
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", ti.tm_hour, ti.tm_min);

        m_disp.setFont(u8g2_font_7x14B_tf);
        int16_t timeW = m_disp.getStrWidth(timeBuf);

        if (m_weatherValid) {
            // Columna izquierda (ancho 64): hora centrada
            int16_t timeX = (64 - timeW) / 2;
            m_disp.drawStr(timeX, 59, timeBuf);

            // Columna derecha (ancho 64): icono + temperatura centrados
            char tempBuf[12];
            snprintf(tempBuf, sizeof(tempBuf), "%d\xb0" "C", (int)round(m_weatherTemp));
            int16_t tempW = m_disp.getStrWidth(tempBuf);

            int16_t iconW = 12;
            int16_t gap = 3;
            int16_t totalW = iconW + gap + tempW;
            int16_t startX = 64 + (64 - totalW) / 2;

            int curMin = ti.tm_hour * 60 + ti.tm_min;
            bool vigoNight = (curMin < m_vigoSunriseMin || curMin >= m_vigoSunsetMin);
            drawWeatherIcon(startX, 47, m_weatherCondition, vigoNight);
            m_disp.drawStr(startX + iconW + gap, 59, tempBuf);
        } else {
            // Si el clima expiró o aún no está disponible: hora centrada abajo
            int16_t timeX = (128 - timeW) / 2;
            m_disp.drawStr(timeX, 59, timeBuf);
        }
    }

    m_disp.sendBuffer();
}

void DisplayManager::setWeather(bool valid, float temp, uint8_t condition) {
    if (m_weatherValid != valid || (int)round(m_weatherTemp) != (int)round(temp) || m_weatherCondition != condition) {
        m_weatherValid = valid;
        m_weatherTemp = temp;
        m_weatherCondition = condition;
        m_dirty = true;
    }
}

void DisplayManager::setWeatherYecla(bool valid, float temp, uint8_t condition) {
    if (m_weatherYeclaValid != valid || (int)round(m_weatherYeclaTemp) != (int)round(temp) || m_weatherYeclaCondition != condition) {
        m_weatherYeclaValid = valid;
        m_weatherYeclaTemp = temp;
        m_weatherYeclaCondition = condition;
        m_dirty = true;
    }
}

void DisplayManager::setSunTimes(int vigoSunriseMin, int vigoSunsetMin, int yeclaSunriseMin, int yeclaSunsetMin) {
    bool changed = false;
    if (m_vigoSunriseMin != vigoSunriseMin || m_vigoSunsetMin != vigoSunsetMin) {
        m_vigoSunriseMin = vigoSunriseMin;
        m_vigoSunsetMin = vigoSunsetMin;
        changed = true;
    }
    if (yeclaSunriseMin > 0 && yeclaSunsetMin > 0) {
        if (m_yeclaSunriseMin != yeclaSunriseMin || m_yeclaSunsetMin != yeclaSunsetMin) {
            m_yeclaSunriseMin = yeclaSunriseMin;
            m_yeclaSunsetMin = yeclaSunsetMin;
            changed = true;
        }
    } else if (changed) {
        // Fallback aproximado si no se proporciona Yecla
        m_yeclaSunriseMin = vigoSunriseMin - 34;
        m_yeclaSunsetMin = vigoSunsetMin - 26;
    }
    if (changed) {
        m_dirty = true;
    }
}

// Iconos meteorológicos 12x12 monocromáticos
static const unsigned char ICON_SUN_12[] U8X8_PROGMEM = {
    0x60, 0x00, 0x02, 0x04, 0x04, 0x02, 0xF0, 0x00, 0xF8, 0x01, 0xFB, 0x0D,
    0xFB, 0x0D, 0xF8, 0x01, 0xF0, 0x00, 0x04, 0x02, 0x02, 0x04, 0x60, 0x00
};
static const unsigned char ICON_MOON_12[] U8X8_PROGMEM = {
    0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x0C, 0x00, 0x1E, 0x00, 0x3E, 0x00,
    0x7E, 0x00, 0xFE, 0x00, 0xFC, 0x01, 0xFC, 0x03, 0xF0, 0x00, 0x00, 0x00
};
static const unsigned char ICON_CLOUD_12[] U8X8_PROGMEM = {
    0x00, 0x00, 0x00, 0x00, 0xE0, 0x00, 0xF0, 0x01, 0xFC, 0x03, 0xFE, 0x07,
    0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00, 0x00, 0x00
};
static const unsigned char ICON_SUN_CLOUD_12[] U8X8_PROGMEM = {
    0x60, 0x00, 0x08, 0x01, 0xF0, 0x00, 0xFB, 0x0D, 0xF8, 0x01, 0x00, 0x00,
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00
};
static const unsigned char ICON_NIGHT_CLOUD_12[] U8X8_PROGMEM = {
    0x04, 0x00, 0x0E, 0x02, 0x04, 0x07, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00,
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00
};
static const unsigned char ICON_DRIZZLE_12[] U8X8_PROGMEM = {
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00,
    0x04, 0x01, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x04, 0x01, 0x00, 0x00
};
static const unsigned char ICON_RAIN_12[] U8X8_PROGMEM = {
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00,
    0x24, 0x01, 0x92, 0x00, 0x00, 0x00, 0x24, 0x01, 0x92, 0x00, 0x00, 0x00
};
static const unsigned char ICON_HEAVY_RAIN_12[] U8X8_PROGMEM = {
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0x00, 0x00,
    0x48, 0x02, 0x24, 0x09, 0x92, 0x04, 0x49, 0x02, 0x24, 0x01, 0x92, 0x00
};
static const unsigned char ICON_STORM_12[] U8X8_PROGMEM = {
    0x70, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xFF, 0x0F, 0xFE, 0x07, 0xC0, 0x00,
    0x60, 0x00, 0xF0, 0x00, 0xC0, 0x00, 0x60, 0x00, 0x30, 0x00, 0x10, 0x00
};
static const unsigned char ICON_FOG_12[] U8X8_PROGMEM = {
    0x00, 0x00, 0xFC, 0x03, 0xFC, 0x03, 0x00, 0x00, 0xFF, 0x03, 0xFF, 0x03,
    0x00, 0x00, 0xF8, 0x0F, 0xF8, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const unsigned char ICON_SNOW_12[] U8X8_PROGMEM = {
    0x60, 0x00, 0xF2, 0x04, 0x64, 0x02, 0x6A, 0x05, 0x9C, 0x03, 0x0F, 0x0F,
    0x0F, 0x0F, 0x9C, 0x03, 0x6A, 0x05, 0x64, 0x02, 0xF2, 0x04, 0x60, 0x00
};

void DisplayManager::drawWeatherIcon(int16_t x, int16_t y, uint8_t condition, bool isNight) {
    const unsigned char* icon = isNight ? ICON_MOON_12 : ICON_SUN_12;
    switch (condition) {
        case 1: // Sun
            icon = isNight ? ICON_MOON_12 : ICON_SUN_12;
            break;
        case 2: // PartlyCloudy
            icon = isNight ? ICON_NIGHT_CLOUD_12 : ICON_SUN_CLOUD_12;
            break;
        case 3: // Cloud
            icon = ICON_CLOUD_12;
            break;
        case 4: // Fog
            icon = ICON_FOG_12;
            break;
        case 5: // Drizzle
            icon = ICON_DRIZZLE_12;
            break;
        case 6: // Rain (moderada)
            icon = ICON_RAIN_12;
            break;
        case 7: // HeavyRain (fuerte / chubascos)
            icon = ICON_HEAVY_RAIN_12;
            break;
        case 8: // Storm
            icon = ICON_STORM_12;
            break;
        case 9: // Snow
            icon = ICON_SNOW_12;
            break;
        default:
            icon = isNight ? ICON_MOON_12 : ICON_SUN_12;
            break;
    }
    m_disp.drawXBMP(x, y, 12, 12, icon);
}

void DisplayManager::drawHand(int cx, int cy, float angleRad, int r, int thickness) {
    int x1 = (int)round(cx + r * sinf(angleRad));
    int y1 = (int)round(cy - r * cosf(angleRad));
    int dx = abs(x1 - cx);
    int dy = abs(y1 - cy);
    if (thickness <= 1) {
        m_disp.drawLine(cx, cy, x1, y1);
    } else if (thickness == 2) {
        if (dy >= dx) {
            m_disp.drawLine(cx, cy, x1, y1);
            m_disp.drawLine(cx + 1, cy, x1 + 1, y1);
        } else {
            m_disp.drawLine(cx, cy, x1, y1);
            m_disp.drawLine(cx, cy + 1, x1, y1 + 1);
        }
    } else { // thickness == 3
        if (dy >= dx) {
            m_disp.drawLine(cx - 1, cy, x1 - 1, y1);
            m_disp.drawLine(cx, cy, x1, y1);
            m_disp.drawLine(cx + 1, cy, x1 + 1, y1);
        } else {
            m_disp.drawLine(cx, cy - 1, x1, y1 - 1);
            m_disp.drawLine(cx, cy, x1, y1);
            m_disp.drawLine(cx, cy + 1, x1, y1 + 1);
        }
    }
}

void DisplayManager::drawAnalogClock(int cx, int cy, const struct tm& ti) {
    // 12 puntos de 1 px: para k = 0..11, ángulo = k * 30° desde las 12 en sentido horario (radio 24)
    for (int k = 0; k < 12; ++k) {
        float rad = k * (float)(M_PI / 6.0);
        int x = (int)round(cx + 24.0f * sinf(rad));
        int y = (int)round(cy - 24.0f * cosf(rad));
        m_disp.drawPixel(x, y);
    }

    // Eje central: 3x3
    m_disp.drawBox(cx - 1, cy - 1, 3, 3);

    // Aguja de la hora: centro a r=13, grosor 3 px. ((h % 12) + min/60) * 30°
    float hAngle = (((ti.tm_hour % 12) + ti.tm_min / 60.0f) * 30.0f) * (float)(M_PI / 180.0);
    drawHand(cx, cy, hAngle, 13, 3);

    // Aguja del minuto: centro a r=19, grosor 2 px. min * 6° (sin fracción)
    float mAngle = (ti.tm_min * 6.0f) * (float)(M_PI / 180.0);
    drawHand(cx, cy, mAngle, 19, 2);

    // Segundero: centro a r=21, grosor 1 px. seg * 6°
    float sAngle = (ti.tm_sec * 6.0f) * (float)(M_PI / 180.0);
    drawHand(cx, cy, sAngle, 21, 1);
}

void DisplayManager::drawDigitalClockV(int centerX, const struct tm& ti) {
    char hhStr[4], mmStr[4];
    snprintf(hhStr, sizeof(hhStr), "%02d", ti.tm_hour);
    snprintf(mmStr, sizeof(mmStr), "%02d", ti.tm_min);

    m_disp.setFont(u8g2_font_logisoso28_tn);
    m_disp.setFontPosTop();
    int wHH = m_disp.getStrWidth(hhStr);
    int wMM = m_disp.getStrWidth(mmStr);
    m_disp.drawStr(centerX - wHH / 2, 2, hhStr);
    m_disp.drawStr(centerX - wMM / 2, 34, mmStr);
}

void DisplayManager::drawStaticWeather(int centerX, const struct tm& ti) {
    m_disp.setFont(u8g2_font_7x14B_tf);
    m_disp.setFontPosTop();

    int curMin = ti.tm_hour * 60 + ti.tm_min;
    bool vigoNight = (curMin < m_vigoSunriseMin || curMin >= m_vigoSunsetMin);
    bool yeclaNight = (curMin < m_yeclaSunriseMin || curMin >= m_yeclaSunsetMin);

    // Línea 1 (alineada al borde superior): Vigo
    int wVigo = m_disp.getStrWidth("Vigo");
    m_disp.drawStr(centerX - wVigo / 2, 0, "Vigo");

    // Línea 2: [icono de clima actual] [temperatura actual]
    char vigoTemp[10];
    snprintf(vigoTemp, sizeof(vigoTemp), "%d\xb0" "C", (int)round(m_weatherValid ? m_weatherTemp : 14.0f));
    int wVT = m_disp.getStrWidth(vigoTemp);
    int block1W = 12 + 3 + wVT;
    int x1 = centerX - block1W / 2;
    drawWeatherIcon(x1, 15 + 1, m_weatherValid ? m_weatherCondition : 1, vigoNight);
    m_disp.drawStr(x1 + 15, 15, vigoTemp);

    // Líneas de separación (espacio libre entre filas 28 y 35)

    // Línea 3: Yecla
    int wYecla = m_disp.getStrWidth("Yecla");
    m_disp.drawStr(centerX - wYecla / 2, 35, "Yecla");

    // Línea 4 (alineada al borde inferior): [icono de clima actual] [temperatura actual]
    char yeclaTemp[10];
    snprintf(yeclaTemp, sizeof(yeclaTemp), "%d\xb0" "C", (int)round(m_weatherYeclaValid ? m_weatherYeclaTemp : 15.0f));
    int wYT = m_disp.getStrWidth(yeclaTemp);
    int block2W = 12 + 3 + wYT;
    int x2 = centerX - block2W / 2;
    drawWeatherIcon(x2, 50 + 1, m_weatherYeclaValid ? m_weatherYeclaCondition : 6, yeclaNight);
    m_disp.drawStr(x2 + 15, 50, yeclaTemp);
}

void DisplayManager::drawFullStandbyFace(uint8_t faceIdx, const struct tm& ti) {
    m_disp.clearBuffer();
    m_disp.setFontPosTop();

    switch (faceIdx) {
        case 0: // a1: Digital vertical izq (32) + Clima fijo der (96)
            drawDigitalClockV(32, ti);
            drawStaticWeather(96, ti);
            break;
        case 1: // b1: Clima fijo izq (32) + Digital vertical der (96)
            drawStaticWeather(32, ti);
            drawDigitalClockV(96, ti);
            break;
        case 2: // c1: Analógico izq (32, 32) + Clima fijo der (96)
            drawAnalogClock(32, 32, ti);
            drawStaticWeather(96, ti);
            break;
        case 3: // d1: Clima fijo izq (32) + Analógico der (96, 32)
            drawStaticWeather(32, ti);
            drawAnalogClock(96, 32, ti);
            break;
    }

    m_disp.setFontPosBaseline();
    m_disp.sendBuffer();
}

void DisplayManager::drawStandby(uint32_t nowMs) {
    (void)nowMs;
    struct tm ti;
    if (!getLocalTime(&ti, 0)) {
        if (m_dirty) {
            m_dirty = false;
            m_disp.clearBuffer();
            m_disp.setFont(u8g2_font_6x10_tr);
            const char* msg = "Sincronizando hora...";
            int16_t mw = m_disp.getStrWidth(msg);
            m_disp.drawStr((128 - mw) / 2, 38, msg);
            m_disp.sendBuffer();
        }
        return;
    }

    // Apagado nocturno entre 01:00 y 06:00
    bool isNight = (ti.tm_hour >= 1 && ti.tm_hour < 6);
    if (isNight) {
        if (!m_inNightPowerSave) {
            m_inNightPowerSave = true;
            m_disp.setPowerSave(1);
            Serial.printf("[standby] Entrando en apagado nocturno (01:00-06:00), hora %02d:%02d\n",
                          ti.tm_hour, ti.tm_min);
        }
        return;
    } else {
        if (m_inNightPowerSave) {
            m_inNightPowerSave = false;
            m_disp.setPowerSave(0);
            m_disp.setContrast(25);
            m_currentStandbyContrast = 25;
            m_dirty = true;
            m_currentStandbyFace = 0xFF;
            Serial.printf("[standby] Saliendo de apagado nocturno, hora %02d:%02d\n",
                          ti.tm_hour, ti.tm_min);
        }
    }

    if (m_currentStandbyContrast != 25) {
        m_currentStandbyContrast = 25;
        m_disp.setContrast(25);
    }

    time_t nowSec = time(nullptr);
    // 4 caras (a1, b1, c1, d1), 120s por cara (ciclo total 8 min)
    uint8_t faceIdx = ((uint32_t)nowSec / 120) % 4;

    // Cambio de cara (cada 120s) o dirty
    if (faceIdx != m_currentStandbyFace || m_dirty) {
        m_currentStandbyFace = faceIdx;
        m_dirty = false;
        m_lastMin = ti.tm_min;
        m_lastSec = ti.tm_sec;
        drawFullStandbyFace(faceIdx, ti);
        const char* faceNames[] = {"a1", "b1", "c1", "d1"};
        Serial.printf("[standby] Cara '%s' activa (ciclo 8m: %u, hora %02d:%02d:%02d)\n",
                      faceNames[faceIdx], (unsigned)(nowSec / 480), ti.tm_hour, ti.tm_min, ti.tm_sec);
        return;
    }

    // Actualizaciones periódicas según cara:
    if (faceIdx == 0 || faceIdx == 1) {
        // Caras a1 y b1 (reloj digital): solo redibujar al cambiar el minuto
        if (ti.tm_min != m_lastMin) {
            m_lastMin = ti.tm_min;
            drawFullStandbyFace(faceIdx, ti);
        }
    } else {
        // Caras c1 y d1 (reloj analógico): redibujar cada segundo para el segundero
        if (ti.tm_sec != m_lastSec) {
            m_lastSec = ti.tm_sec;
            m_lastMin = ti.tm_min;
            drawFullStandbyFace(faceIdx, ti);
        }
    }
}

void DisplayManager::drawStatusLine() {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d/%d", (int)m_stationIndex + 1, (int)m_stationCount);

    m_disp.setFont(u8g2_font_6x10_tr);
    int16_t w = m_disp.getStrWidth(buf);
    m_disp.drawStr((128 - w) / 2, 10, buf);

    if (!m_wifi) {
        int16_t nw = m_disp.getStrWidth("No wifi");
        m_disp.drawStr(128 - nw, 10, "No wifi");
    }

    m_disp.drawHLine(0, 13, 128);
}

void DisplayManager::drawWrappedCentered(const char* text) {
    if (!text || text[0] == '\0') return;

    char src[48];
    strncpy(src, text, sizeof(src) - 1);
    src[sizeof(src) - 1] = '\0';

    char lines[3][48] = {{0}};
    uint8_t nLines = 0;
    int16_t lineW[3] = {0, 0, 0};

    char* tok = strtok(src, " ");
    while (tok != nullptr) {
        int16_t tokW = m_disp.getUTF8Width(tok);
        if (nLines > 0 && lineW[nLines - 1] + 1 + tokW <= 124) {
            strcat(lines[nLines - 1], " ");
            strcat(lines[nLines - 1], tok);
            lineW[nLines - 1] += 1 + tokW;
        } else if (nLines < 3) {
            strcpy(lines[nLines], tok);
            lineW[nLines] = tokW;
            nLines++;
        } else {
            break;
        }
        tok = strtok(nullptr, " ");
    }

    if (nLines == 0) return;

    // Área útil para el nombre de emisora: [Y=14..43]
    // 1 línea  -> baseline en Y=30
    // 2 líneas -> baseline en Y=24 e Y=37
    int16_t startY = 30 - ((nLines - 1) * 13) / 2;

    for (uint8_t i = 0; i < nLines; i++) {
        int16_t x = (128 - lineW[i]) / 2;
        if (x < 0) x = 0;
        m_disp.drawUTF8(x, startY + (i * 13), lines[i]);
    }
}

void DisplayManager::drawVolumeBar(uint8_t vol) {
    const uint16_t barW = 104;
    const uint16_t barH = 16;
    int16_t x = (128 - barW) / 2;
    int16_t y = 32;

    char buf[12];
    snprintf(buf, sizeof(buf), "VOL");
    m_disp.setFont(u8g2_font_6x10_tr);
    m_disp.drawStr((128 - m_disp.getUTF8Width(buf)) / 2, y - 4, buf);

    uint16_t fill = (uint16_t)((uint32_t)vol * barW / VOLUME_STEPS);
    m_disp.drawFrame(x, y, barW, barH);
    if (fill > 2) m_disp.drawBox(x + 1, y + 1, fill - 2, barH - 2);

    snprintf(buf, sizeof(buf), "%d", vol);
    m_disp.setFont(u8g2_font_8x13_tr);
    m_disp.drawStr((128 - m_disp.getUTF8Width(buf)) / 2, y + barH + 13, buf);
}

void DisplayManager::drawPresetSaved(uint8_t presetNum) {
    m_disp.drawRFrame(2, 2, 124, 60, 4);
    m_disp.drawBox(4, 4, 120, 16);

    char title[24];
    snprintf(title, sizeof(title), "MEMORIA %u GUARDADA", (unsigned)presetNum);
    m_disp.setDrawColor(0);
    m_disp.setFont(u8g2_font_6x10_tr);
    int16_t tw = m_disp.getStrWidth(title);
    m_disp.drawStr((128 - tw) / 2, 15, title);
    m_disp.setDrawColor(1);

    m_disp.setFont(u8g2_font_7x14B_tf);
    char stName[22];
    strncpy(stName, m_stationName, sizeof(stName) - 1);
    stName[sizeof(stName) - 1] = '\0';
    int16_t sw = m_disp.getUTF8Width(stName);
    if (sw > 116) {
        m_disp.setFont(u8g2_font_6x10_tf);
        sw = m_disp.getUTF8Width(stName);
    }
    int16_t sx = (128 - sw) / 2;
    if (sx < 6) sx = 6;
    m_disp.drawUTF8(sx, 43, stName);
}

void DisplayManager::showOtaProgress(unsigned int progress, unsigned int total) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.sleepOff();
        m_standby = false;
    }
    m_dirty = false;

    uint8_t pct = (total > 0) ? (uint8_t)((progress * 100) / total) : 0;
    if (pct > 100) pct = 100;

    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_6x10_tr);
    const char* title = "ACTUALIZANDO (OTA)";
    int tw = m_disp.getStrWidth(title);
    m_disp.drawStr((128 - tw) / 2, 16, title);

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
    m_disp.setFont(u8g2_font_7x14B_tr);
    int pw = m_disp.getStrWidth(buf);
    m_disp.drawStr((128 - pw) / 2, 56, buf);

    m_disp.sendBuffer();
}

void DisplayManager::showOtaSuccess() {
    if (!m_present) return;
    m_dirty = false;
    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tr);
    const char* title = "COMPLETADO";
    int tw = m_disp.getStrWidth(title);
    m_disp.drawStr((128 - tw) / 2, 26, title);

    m_disp.setFont(u8g2_font_6x10_tr);
    const char* sub = "Reiniciando...";
    int sw = m_disp.getStrWidth(sub);
    m_disp.drawStr((128 - sw) / 2, 46, sub);
    m_disp.sendBuffer();
}

void DisplayManager::showOtaError(const char* err) {
    if (!m_present) return;
    m_dirty = false;
    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tr);
    const char* title = "ERROR OTA";
    int tw = m_disp.getStrWidth(title);
    m_disp.drawStr((128 - tw) / 2, 26, title);

    m_disp.setFont(u8g2_font_6x10_tr);
    const char* msg = err ? err : "Fallo de subida";
    int sw = m_disp.getStrWidth(msg);
    m_disp.drawStr((128 - sw) / 2, 46, msg);
    m_disp.sendBuffer();
}

void DisplayManager::showRescueAp(const char* ssid, const char* ip) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.sleepOff();
        m_disp.setContrast(255);
        m_standby = false;
    }
    m_dirty = false;

    m_disp.clearBuffer();
    m_disp.drawRFrame(0, 0, 128, 64, 3);
    m_disp.drawBox(2, 2, 124, 15);
    m_disp.setDrawColor(0);
    m_disp.setFont(u8g2_font_6x10_tr);
    const char* hdr = "CONFIGURAR WIFI";
    m_disp.drawStr((128 - m_disp.getStrWidth(hdr)) / 2, 13, hdr);
    m_disp.setDrawColor(1);

    char l1[32];
    snprintf(l1, sizeof(l1), "Red: %s", ssid ? ssid : RESCUE_AP_SSID);
    m_disp.drawStr((128 - m_disp.getStrWidth(l1)) / 2, 33, l1);

    char l2[32];
    snprintf(l2, sizeof(l2), "http://%s", ip ? ip : "192.168.4.1");
    m_disp.drawStr((128 - m_disp.getStrWidth(l2)) / 2, 47, l2);

    const char* l3 = "Pulsa OK para salir";
    m_disp.drawStr((128 - m_disp.getStrWidth(l3)) / 2, 60, l3);
    m_disp.sendBuffer();
}

void DisplayManager::showStatusMessage(const char* title, const char* line1, const char* line2) {
    if (!m_present) return;
    if (m_standby) {
        m_disp.sleepOff();
        m_disp.setContrast(255);
        m_standby = false;
    }
    m_dirty = false;

    m_disp.clearBuffer();
    m_disp.setFont(u8g2_font_7x14B_tr);
    if (title) {
        m_disp.drawStr((128 - m_disp.getStrWidth(title)) / 2, 20, title);
    }
    m_disp.setFont(u8g2_font_6x10_tr);
    if (line1) {
        m_disp.drawStr((128 - m_disp.getStrWidth(line1)) / 2, 40, line1);
    }
    if (line2) {
        m_disp.drawStr((128 - m_disp.getStrWidth(line2)) / 2, 54, line2);
    }
    m_disp.sendBuffer();
}