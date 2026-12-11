#include "DailyContent.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

namespace {

static const char* DAILY_FS_PATH   = "/daily.json";
static const char* DAILY_ETAG_PATH = "/daily.etag";
static constexpr size_t DAILY_MAX_BYTES = 32768;

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (!dst || dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

} // namespace

void DailyContent::begin() {
    m_loaded = false;
    m_rawJson = "";
    m_etag = "";

    if (!LittleFS.begin(true)) {
        Serial.println("[daily] LittleFS no disponible");
        return;
    }

    if (LittleFS.exists(DAILY_ETAG_PATH)) {
        File ef = LittleFS.open(DAILY_ETAG_PATH, "r");
        if (ef && ef.size() > 0 && ef.size() < 128) {
            m_etag = ef.readString();
            m_etag.trim();
        }
        if (ef) ef.close();
    }

    if (LittleFS.exists(DAILY_FS_PATH)) {
        File f = LittleFS.open(DAILY_FS_PATH, "r");
        if (f && f.size() > 0 && f.size() <= DAILY_MAX_BYTES) {
            String content = f.readString();
            f.close();
            if (validateJson(content)) {
                m_rawJson = content;
                m_loaded = true;
                Serial.printf("[daily] Cargado /daily.json (%u bytes)\n", (unsigned)m_rawJson.length());
                return;
            }
        } else if (f) {
            f.close();
        }
    }

    Serial.println("[daily] Sin /daily.json local todavia");
}

bool DailyContent::validateJson(const String& payload) const {
    if (payload.length() == 0 || payload.length() > DAILY_MAX_BYTES) return false;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload);
    if (err || !doc.is<JsonObject>()) {
        return false;
    }
    return doc["events"].is<JsonArray>() || doc["days"].is<JsonObject>();
}

bool DailyContent::syncRemote(const char* url, const char* bearerToken, bool* changedOut) {
    if (changedOut) *changedOut = false;
    if (!WiFi.isConnected() || !url || strlen(url) < 8) {
        return false;
    }

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setUserAgent("ESP32-Radio/2.0");

    const char* headerKeys[] = {"ETag"};
    http.collectHeaders(headerKeys, 1);

    if (!http.begin(client, url)) {
        Serial.println("[daily] Error en http.begin");
        return false;
    }

    if (bearerToken && bearerToken[0] != '\0') {
        String auth = "Bearer ";
        auth += bearerToken;
        http.addHeader("Authorization", auth);
    }
    if (m_etag.length() > 0) {
        http.addHeader("If-None-Match", m_etag);
    }

    int code = http.GET();
    if (code == HTTP_CODE_NOT_MODIFIED) {
        Serial.println("[daily] Sin cambios (HTTP 304 ETag)");
        http.end();
        client.stop();
        return true;
    }

    if (code != HTTP_CODE_OK) {
        Serial.printf("[daily] HTTP error: %d\n", code);
        http.end();
        client.stop();
        return false;
    }

    String newEtag = http.header("ETag");
    newEtag.trim();
    String payload = http.getString();
    http.end();
    client.stop();

    if (!validateJson(payload)) {
        Serial.println("[daily] JSON remoto invalido; se mantiene cache local");
        return false;
    }

    bool changed = (!m_loaded || payload != m_rawJson);
    if (changed) {
        m_rawJson = payload;
        m_loaded = true;
        File f = LittleFS.open(DAILY_FS_PATH, "w");
        if (f) {
            f.print(m_rawJson);
            f.close();
        }
        Serial.printf("[daily] Actualizado /daily.json (%u bytes)\n", (unsigned)m_rawJson.length());
    } else {
        Serial.println("[daily] Contenido identico; sin escritura en flash");
    }

    if (newEtag.length() > 0 && newEtag != m_etag) {
        m_etag = newEtag;
        File ef = LittleFS.open(DAILY_ETAG_PATH, "w");
        if (ef) {
            ef.print(m_etag);
            ef.close();
        }
    }

    if (changedOut) *changedOut = changed;
    return true;
}

bool DailyContent::hasContentForDate(const struct tm& ti) const {
    DailyCardData tmp;
    return getCardForTurn(ti, 0, tmp);
}

bool DailyContent::getCardForTurn(const struct tm& ti, uint32_t turnIndex, DailyCardData& out) const {
    out = DailyCardData{};
    if (!m_loaded || m_rawJson.length() == 0) {
        return false;
    }

    JsonDocument doc;
    if (deserializeJson(doc, m_rawJson)) {
        return false;
    }

    char mmdd[8];
    char yyyymmdd[16];
    snprintf(mmdd, sizeof(mmdd), "%02d-%02d", ti.tm_mon + 1, ti.tm_mday);
    snprintf(yyyymmdd, sizeof(yyyymmdd), "%04d-%02d-%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);

    // 1. Buscar eventos coincidentes hoy (MM-DD anual o YYYY-MM-DD puntual)
    static constexpr uint8_t MAX_DAY_MATCHES = 6;
    const char* evTitles[MAX_DAY_MATCHES] = {0};
    const char* evNotes[MAX_DAY_MATCHES]  = {0};
    uint8_t evCount = 0;

    JsonArrayConst events = doc["events"].as<JsonArrayConst>();
    if (!events.isNull()) {
        for (JsonObjectConst ev : events) {
            if (evCount >= MAX_DAY_MATCHES) break;
            const char* dt = ev["date"] | "";
            if (strcmp(dt, mmdd) == 0 || strcmp(dt, yyyymmdd) == 0) {
                const char* title = ev["title"] | "";
                const char* note  = ev["note"]  | "";
                if (title[0] != '\0' || note[0] != '\0') {
                    evTitles[evCount] = title;
                    evNotes[evCount]  = note;
                    evCount++;
                }
            }
        }
    }

    // 2. Buscar textos del día (array de 1..N cadenas o cadena única)
    const char* dayTexts[MAX_DAY_MATCHES] = {0};
    uint8_t dayCount = 0;

    JsonObjectConst days = doc["days"].as<JsonObjectConst>();
    if (!days.isNull()) {
        JsonVariantConst entry = days[mmdd];
        if (entry.isNull()) {
            entry = days[yyyymmdd];
        }
        if (entry.is<JsonArrayConst>()) {
            for (JsonVariantConst item : entry.as<JsonArrayConst>()) {
                if (dayCount >= MAX_DAY_MATCHES) break;
                if (item.is<const char*>()) {
                    const char* s = item.as<const char*>();
                    if (s && s[0] != '\0') {
                        dayTexts[dayCount++] = s;
                    }
                } else if (item.is<JsonObjectConst>()) {
                    const char* s = item["text"] | "";
                    if (s[0] != '\0') {
                        dayTexts[dayCount++] = s;
                    }
                }
            }
        } else if (entry.is<const char*>()) {
            const char* s = entry.as<const char*>();
            if (s && s[0] != '\0') {
                dayTexts[dayCount++] = s;
            }
        } else if (entry.is<JsonObjectConst>()) {
            const char* s = entry["text"] | "";
            if (s[0] != '\0') {
                dayTexts[dayCount++] = s;
            }
        }
    }

    if (evCount == 0 && dayCount == 0) {
        return false;
    }

    // Regla aprobada:
    // - Si hay evento(s) y texto(s) del día: vueltas 1 y 2 -> evento; vuelta 3 -> texto del día (50% si hay 2).
    // - Si solo hay evento(s): evento.
    // - Si solo hay texto(s) del día: alterna 50% entre los textos.
    bool showEvent = false;
    uint32_t evSlot = 0;
    uint32_t daySlot = 0;

    if (evCount > 0 && dayCount > 0) {
        uint32_t mod3 = turnIndex % 3;
        if (mod3 < 2) {
            showEvent = true;
            evSlot = (turnIndex / 3) * 2 + mod3;
        } else {
            showEvent = false;
            daySlot = turnIndex / 3;
        }
    } else if (evCount > 0) {
        showEvent = true;
        evSlot = turnIndex;
    } else {
        showEvent = false;
        daySlot = turnIndex;
    }

    out.valid = true;
    out.isEvent = showEvent;
    if (showEvent) {
        uint8_t idx = (uint8_t)(evSlot % evCount);
        copyStr(out.title, sizeof(out.title), evTitles[idx]);
        copyStr(out.text, sizeof(out.text), evNotes[idx]);
    } else {
        uint8_t idx = (uint8_t)(daySlot % dayCount);
        out.title[0] = '\0';
        copyStr(out.text, sizeof(out.text), dayTexts[idx]);
    }

    return true;
}
