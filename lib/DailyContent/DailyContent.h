#pragma once

#include <Arduino.h>
#include <time.h>

struct DailyCardData {
    bool valid = false;
    bool isEvent = false;
    char title[48] = {0};
    char text[128] = {0};
};

class DailyContent {
public:
    void begin();
    bool syncRemote(const char* url, const char* bearerToken, bool* changedOut = nullptr);

    bool hasContentForDate(const struct tm& ti) const;
    bool getCardForTurn(const struct tm& ti, uint32_t turnIndex, DailyCardData& out) const;

private:
    String m_rawJson;
    String m_etag;
    bool   m_loaded = false;

    bool validateJson(const String& payload) const;
};
