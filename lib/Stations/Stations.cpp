#include "Stations.h"

#include <memory>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>

namespace {

struct DefaultStationDef {
    const char* name;
    const char* url;
    int8_t trimDb;
};

static const DefaultStationDef DEFAULT_STATIONS[] = {
    {"SER Radio Vigo",         "http://playerservices.streamtheworld.com/api/livestream-redirect/SER_ASO_VIGO.mp3", 0},
    {"Onda Cero Vigo",         "http://playerservices.streamtheworld.com/api/livestream-redirect/OC_VIGOAAC.aac", 0},
    {"Radio Galega",           "https://crtvg-radiogalega-hls.flumotion.cloud/playlist.m3u8", 0},
    {"Son Galicia Radio",      "https://crtvg-songalicia-hls.flumotion.cloud/playlist.m3u8", 0},
    {"Radio Nacional Galicia", "http://dispatcher.rndfnk.com/crtve/rne1/gal/aac/high", 0},
    {"COPE Vigo",              "http://wecast-bl01.flumotion.com/copesedes/vigo.mp3", 0},
    {"Radio 5 Galicia",        "http://dispatcher.rndfnk.com/crtve/rne5/lcg/aac/high", 0},
    {"Europa FM Vigo",         "http://playerservices.streamtheworld.com/api/livestream-redirect/EFM_VIGOAAC.aac", -2},
    {"LOS40",                  "http://playerservices.streamtheworld.com/api/livestream-redirect/LOS40.mp3", -2},
    {"LOS40 Classic",          "http://playerservices.streamtheworld.com/api/livestream-redirect/LOS40_CLASSIC.mp3", -2},
    {"Cadena Dial",            "http://playerservices.streamtheworld.com/api/livestream-redirect/CADENADIAL.mp3", -2},
    {"Kiss FM",                "https://adhandler.kissfmradio.cires21.com/get_link?url=https://bbkissfm.kissfmradio.cires21.com:8443/bbkissfm/mp3/icecast.audio&gdpr=0&gdpr_consent=false", -2},
    {"Melodia FM",             "http://playerservices.streamtheworld.com/api/livestream-redirect/MELODIA_FMAAC.aac", -2},
    {"Cadena 100",             "http://flucast09-h-cloud.flumotion.com/cope/cadena100.mp3", -2},
    {"Radio Galega Musica",    "https://crtvg-radiogalega-musica-hls.flumotion.cloud/playlist.m3u8", 0},
    {"Radiolé",                "http://playerservices.streamtheworld.com/api/livestream-redirect/RADIOLE.mp3", -2},
    {"Radio Swiss Jazz",       "http://stream.srg-ssr.ch/srgssr/rsj/aac/192", 0},
    {"Radio Swiss Classic",    "http://stream.srg-ssr.ch/srgssr/rsc_de/aac/192", 0},
    {"FIP Radio France",       "http://icecast.radiofrance.fr/fip-hifi.aac", 0},
    {"SomaFM Groove Salad",    "http://ice1.somafm.com/groovesalad-128-aac", 0},
    {"Radio Swiss Pop",        "http://stream.srg-ssr.ch/srgssr/rsp/aac/192", 0},
    {"FIP Pop",                "http://icecast.radiofrance.fr/fippop-hifi.aac", 0},
    {"Radio Paradise Mellow",  "http://stream.radioparadise.com/mellow-128", -2},
    {"M80 Rádio",              "https://stream-icy.bauermedia.pt/m80.aac", -2},
    {"Smooth FM",              "https://stream-icy.bauermedia.pt/smooth.aac", -2}
};

static constexpr uint8_t DEFAULT_STATION_COUNT =
    sizeof(DEFAULT_STATIONS) / sizeof(DEFAULT_STATIONS[0]);

static const char* STATIONS_FS_PATH = "/stations.json";

Station s_stations[STATION_COUNT_MAX];
uint8_t s_stationCount = 0;
bool s_fsReady = false;
bool s_loadedFromFs = false;

static constexpr uint8_t MAX_PRIVATE_STATIONS = 4;
Station s_privStations[MAX_PRIVATE_STATIONS];
uint8_t s_privCount = 0;

void appendPrivateStations(Station* list, uint8_t& count) {
    for (uint8_t p = 0; p < s_privCount && count < STATION_COUNT_MAX; ++p) {
        bool exists = false;
        for (uint8_t i = 0; i < count; ++i) {
            if (strcmp(list[i].url, s_privStations[p].url) == 0) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            list[count++] = s_privStations[p];
        }
    }
}

void loadDefaultStations() {
    s_stationCount = 0;
    for (uint8_t i = 0; i < DEFAULT_STATION_COUNT && i < STATION_COUNT_MAX; ++i) {
        strncpy(s_stations[i].name, DEFAULT_STATIONS[i].name, sizeof(s_stations[i].name) - 1);
        s_stations[i].name[sizeof(s_stations[i].name) - 1] = '\0';
        strncpy(s_stations[i].url, DEFAULT_STATIONS[i].url, sizeof(s_stations[i].url) - 1);
        s_stations[i].url[sizeof(s_stations[i].url) - 1] = '\0';
        s_stations[i].trimDb = DEFAULT_STATIONS[i].trimDb;
        s_stations[i].qrUrl[0] = '\0';
        s_stationCount++;
    }
    appendPrivateStations(s_stations, s_stationCount);
    s_loadedFromFs = false;
}

bool parseAndApplyJson(const String& payload, bool* changedOut) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload);
    if (err) {
        Serial.printf("[stations] Error JSON: %s\n", err.c_str());
        return false;
    }

    JsonArray arr;
    if (doc.is<JsonArray>()) {
        arr = doc.as<JsonArray>();
    } else if (doc["stations"].is<JsonArray>()) {
        arr = doc["stations"].as<JsonArray>();
    } else {
        Serial.println("[stations] JSON invalido: falta array de emisoras");
        return false;
    }

    std::unique_ptr<Station[]> temp(new (std::nothrow) Station[STATION_COUNT_MAX]);
    if (!temp) {
        Serial.println("[stations] Sin memoria para parsear emisoras");
        return false;
    }
    uint8_t count = 0;

    for (JsonObject obj : arr) {
        if (obj["hidden"] | false) continue;
        if (count >= STATION_COUNT_MAX) break;
        const char* name = obj["name"] | "";
        const char* url  = obj["url"]  | "";
        if (strlen(name) == 0 || strlen(url) < 8) continue;
        if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) continue;

        strncpy(temp[count].name, name, sizeof(temp[count].name) - 1);
        temp[count].name[sizeof(temp[count].name) - 1] = '\0';
        strncpy(temp[count].url, url, sizeof(temp[count].url) - 1);
        temp[count].url[sizeof(temp[count].url) - 1] = '\0';
        int trim = obj["trimDb"] | 0;
        if (trim < DSP_STATION_TRIM_MIN_DB) trim = DSP_STATION_TRIM_MIN_DB;
        if (trim > DSP_STATION_TRIM_MAX_DB) trim = DSP_STATION_TRIM_MAX_DB;
        temp[count].trimDb = (int8_t)trim;
        const char* qrUrl = obj["qrUrl"] | "";
        strncpy(temp[count].qrUrl, qrUrl, sizeof(temp[count].qrUrl) - 1);
        temp[count].qrUrl[sizeof(temp[count].qrUrl) - 1] = '\0';
        count++;
    }

    if (count == 0) {
        Serial.println("[stations] JSON sin emisoras validas; se mantiene lista actual");
        return false;
    }

    appendPrivateStations(temp.get(), count);

    bool changed = (count != s_stationCount);
    if (!changed) {
        for (uint8_t i = 0; i < count; ++i) {
            if (strcmp(temp[i].name, s_stations[i].name) != 0 ||
                strcmp(temp[i].url, s_stations[i].url) != 0 ||
                temp[i].trimDb != s_stations[i].trimDb ||
                strcmp(temp[i].qrUrl, s_stations[i].qrUrl) != 0) {
                changed = true;
                break;
            }
        }
    }

    memcpy(s_stations, temp.get(), sizeof(Station) * count);
    s_stationCount = count;

    if (changedOut) *changedOut = changed;
    return true;
}

} // namespace

void stationsClearPrivate() {
    s_privCount = 0;
}

void stationsAddPrivate(const char* name, const char* url, int8_t trimDb, const char* qrUrl) {
    if (s_privCount >= MAX_PRIVATE_STATIONS) return;
    if (!name || !url || strlen(name) == 0 || strlen(url) < 8) return;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) return;

    Station& st = s_privStations[s_privCount];
    strncpy(st.name, name, sizeof(st.name) - 1);
    st.name[sizeof(st.name) - 1] = '\0';
    strncpy(st.url, url, sizeof(st.url) - 1);
    st.url[sizeof(st.url) - 1] = '\0';
    if (trimDb < DSP_STATION_TRIM_MIN_DB) trimDb = DSP_STATION_TRIM_MIN_DB;
    if (trimDb > DSP_STATION_TRIM_MAX_DB) trimDb = DSP_STATION_TRIM_MAX_DB;
    st.trimDb = trimDb;
    if (qrUrl && strlen(qrUrl) > 0) {
        strncpy(st.qrUrl, qrUrl, sizeof(st.qrUrl) - 1);
        st.qrUrl[sizeof(st.qrUrl) - 1] = '\0';
    } else {
        st.qrUrl[0] = '\0';
    }
    s_privCount++;
}

void stationsSetPrivate(const char* name, const char* url, int8_t trimDb, const char* qrUrl) {
    stationsClearPrivate();
    stationsAddPrivate(name, url, trimDb, qrUrl);
}

void stationsBegin() {
    loadDefaultStations();

    if (!LittleFS.begin(true)) {
        Serial.println("[stations] LittleFS no disponible, usando emisoras embebidas");
        s_fsReady = false;
        return;
    }
    s_fsReady = true;

    if (LittleFS.exists(STATIONS_FS_PATH)) {
        File f = LittleFS.open(STATIONS_FS_PATH, "r");
        if (f && f.size() > 0 && f.size() < 16384) {
            String content = f.readString();
            f.close();
            if (parseAndApplyJson(content, nullptr)) {
                s_loadedFromFs = true;
                Serial.printf("[stations] Cargadas %u emisoras desde LittleFS\n", (unsigned)s_stationCount);
                return;
            }
        } else if (f) {
            f.close();
        }
    }

    Serial.printf("[stations] Usando %u emisoras embebidas por defecto\n", (unsigned)s_stationCount);
}

uint8_t stationsCount() {
    return s_stationCount;
}

const Station& stationGet(uint8_t idx) {
    if (s_stationCount == 0) {
        loadDefaultStations();
    }
    if (idx >= s_stationCount) idx = 0;
    return s_stations[idx];
}

int8_t stationsFindByUrl(const char* url) {
    if (!url || strlen(url) == 0) return -1;
    for (uint8_t i = 0; i < s_stationCount; ++i) {
        if (strcmp(s_stations[i].url, url) == 0) {
            return (int8_t)i;
        }
    }
    return -1;
}

bool stationsLoadedFromFs() {
    return s_loadedFromFs;
}

bool stationsSyncRemote(const char* url, bool* changedOut) {
    if (changedOut) *changedOut = false;
    if (!url || strlen(url) < 8) return false;

    Serial.printf("[stations] Comprobando lista remota: %s\n", url);

    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(10000);

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(10000);

    if (!http.begin(client, url)) {
        Serial.println("[stations] Error iniciando HTTPClient");
        client.stop();
        return false;
    }

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[stations] HTTP %d al descargar stations.json\n", code);
        http.end();
        client.stop();
        return false;
    }

    int len = http.getSize();
    if (len > 16384) {
        Serial.printf("[stations] Archivo demasiado grande (%d bytes)\n", len);
        http.end();
        client.stop();
        return false;
    }

    String payload = http.getString();
    http.end();
    client.stop();

    bool changed = false;
    if (!parseAndApplyJson(payload, &changed)) {
        return false;
    }

    if (changedOut) *changedOut = changed;

    if (s_fsReady && (changed || !s_loadedFromFs)) {
        File f = LittleFS.open(STATIONS_FS_PATH, "w");
        if (f) {
            f.print(payload);
            f.close();
            s_loadedFromFs = true;
            Serial.printf("[stations] Lista remota guardada en LittleFS (%u emisoras, cambios=%d)\n",
                          (unsigned)s_stationCount, changed ? 1 : 0);
        } else {
            Serial.println("[stations] Error escribiendo /stations.json en LittleFS");
        }
    } else {
        Serial.printf("[stations] Lista remota sin cambios (%u emisoras)\n", (unsigned)s_stationCount);
    }

    return true;
}
