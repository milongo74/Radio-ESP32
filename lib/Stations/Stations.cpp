#include "Stations.h"

const Station STATIONS[STATION_COUNT_MAX] = {
    {"SER Radio Vigo",        "http://playerservices.streamtheworld.com/api/livestream-redirect/SER_ASO_VIGOAAC.aac"},
    {"Onda Cero Vigo",        "http://playerservices.streamtheworld.com/api/livestream-redirect/OC_VIGOAAC.aac"},
    {"Radio Galega",          "https://crtvg-radiogalega-hls.flumotion.cloud/playlist.m3u8"},
    {"Son Galicia Radio",     "https://crtvg-songalicia-hls.flumotion.cloud/playlist.m3u8"},
    {"Radio Nacional Galicia", "http://dispatcher.rndfnk.com/crtve/rne1/gal/mp3/high"},
    {"COPE Vigo",             "http://wecast-bl01.flumotion.com/copesedes/vigo.mp3"},
    {"Radio 5 Galicia",       "http://dispatcher.rndfnk.com/crtve/rne5/lcg/mp3/high"},
    {"Europa FM Vigo",        "http://playerservices.streamtheworld.com/api/livestream-redirect/EFM_VIGOAAC.aac"},
    {"LOS40 Vigo",            "http://playerservices.streamtheworld.com/api/livestream-redirect/LOS40_ASO_VIGOAAC.aac"},
    {"LOS40 Classic Vigo",    "http://playerservices.streamtheworld.com/api/livestream-redirect/LOS40CL_ASO_VIGO.mp3"},
    {"Cadena Dial",           "http://playerservices.streamtheworld.com/api/livestream-redirect/CADENADIALAAC.aac"},
    {"Kiss FM Galicia",       "http://server8.emitironline.com:18394/stream"},
    {"Melodia FM",            "http://playerservices.streamtheworld.com/api/livestream-redirect/MELODIA_FMAAC.aac"},
    {"Cadena 100",            "http://cadena100-streamers-mp3.flumotion.com/cope/cadena100.mp3"},
    {"Radio Galega Musica",   "https://crtvg-radiogalega-musica-hls.flumotion.cloud/playlist.m3u8"},
    {"Radiolé",               "http://playerservices.streamtheworld.com/api/livestream-redirect/RADIOLE_AAC.aac"},
    {"Radio Swiss Jazz",      "http://stream.srg-ssr.ch/m/rsj/mp3_128"},
    {"Radio Swiss Classic",   "http://stream.srg-ssr.ch/m/rsc_de/mp3_128"},
    {"FIP Radio France",      "http://icecast.radiofrance.fr/fip-midfi.mp3"},
    {"SomaFM Groove Salad",   "http://ice1.somafm.com/groovesalad-128-mp3"}
};

const uint8_t STATION_COUNT = STATION_COUNT_MAX;

