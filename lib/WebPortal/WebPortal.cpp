#include "WebPortal.h"

#include <ArduinoJson.h>
#include <Update.h>
#include <WiFi.h>

#include "../../include/config.h"
#include "Stations.h"

namespace {

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Radio ESP32</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--txt:#f8fafc;--mut:#94a3b8;--acc:#38bdf8;--ok:#22c55e;--err:#ef4444;--bdr:#334155}
  *{box-sizing:border-box}
  body{margin:0;padding:16px;font-family:-apple-system,BlinkMacSystemFont,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt);max-width:520px;margin:0 auto}
  h1{font-size:1.35rem;margin:0 0 12px;display:flex;justify-content:space-between;align-items:center}
  .badge{font-size:.75rem;background:var(--card);border:1px solid var(--bdr);padding:3px 8px;border-radius:99px;color:var(--acc)}
  .card{background:var(--card);border:1px solid var(--bdr);border-radius:12px;padding:14px;margin-bottom:14px}
  .card h2{font-size:1rem;margin:0 0 10px;color:var(--acc)}
  .row{display:flex;justify-content:space-between;padding:5px 0;border-bottom:1px solid #283548;font-size:.9rem}
  .row:last-child{border-bottom:none}
  .k{color:var(--mut)}
  label{display:block;font-size:.85rem;color:var(--mut);margin:8px 0 4px}
  input,select{width:100%;padding:10px;border-radius:8px;border:1px solid var(--bdr);background:#0f172a;color:var(--txt);font-size:.95rem}
  button{width:100%;padding:11px;border-radius:8px;border:none;background:var(--acc);color:#0f172a;font-weight:700;font-size:.95rem;cursor:pointer;margin-top:10px}
  button.sec{background:#334155;color:var(--txt)}
  button.dan{background:#7f1d1d;color:#fecaca}
  button:disabled{opacity:.5}
  .grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
  .msg{margin-top:10px;font-size:.88rem;padding:8px 10px;border-radius:8px;display:none}
  .msg.ok{display:block;background:#14532d;color:#bbf7d0}
  .msg.err{display:block;background:#7f1d1d;color:#fecaca}
  .bar{width:100%;height:12px;background:#0f172a;border-radius:99px;overflow:hidden;margin-top:10px;display:none}
  .fill{height:100%;width:0%;background:var(--ok);transition:width .2s}
</style>
</head>
<body>
  <h1>Radio ESP32 <span class="badge" id="ver">v...</span></h1>

  <div class="card">
    <h2>Estado</h2>
    <div class="row"><span class="k">Wi-Fi</span><span id="wifi">...</span></div>
    <div class="row"><span class="k">IP</span><span id="ip">...</span></div>
    <div class="row"><span class="k">Emisora</span><span id="st">...</span></div>
    <div class="row"><span class="k">Frecuencia audio</span><span id="sr">...</span></div>
    <div class="row"><span class="k">Lista emisoras</span><span id="stcnt">...</span></div>
    <div class="row"><span class="k">Último OTA</span><span id="ota">...</span></div>
    <div class="grid">
      <button onclick="post('/api/check-ota','Buscando actualización en GitHub...')">Buscar OTA</button>
      <button class="sec" onclick="post('/api/sync-stations','Sincronizando emisoras...')">Actualizar emisoras</button>
    </div>
    <label for="eqSel">Ecualización (EQ)</label>
    <select id="eqSel" onchange="setEq(this.value)">
      <option value="0">EQ 0: Plana (0 / 0 / 0 dB — OFF)</option>
      <option value="1">EQ 1: Cálida (0 / -5 / -10 dB)</option>
      <option value="2">EQ 2: Home Mini (0 / -8 / -3 dB)</option>
      <option value="3">EQ 3: Voz clara (-10 / 0 / -3 dB)</option>
    </select>
    <div class="msg" id="stMsg"></div>
  </div>

  <div class="card">
    <h2>Configurar Wi-Fi</h2>
    <button class="sec" id="scanBtn" onclick="scanWifi()">Buscar redes Wi-Fi cercanas</button>
    <select id="netSel" style="display:none;margin-top:8px" onchange="if(this.value)document.getElementById('ssid').value=this.value"></select>
    <label for="ssid">Nombre de red (SSID)</label>
    <input id="ssid" type="text" placeholder="Nombre del Wi-Fi">
    <label for="pass">Contraseña</label>
    <input id="pass" type="password" placeholder="Contraseña del Wi-Fi">
    <button onclick="saveWifi()">Guardar Wi-Fi y reiniciar</button>
    <button class="sec" onclick="resetWifi()">Restaurar Wi-Fi original</button>
    <div class="msg" id="wifiMsg"></div>
  </div>

  <div class="card">
    <h2>Actualizar firmware manual (.bin)</h2>
    <input id="binFile" type="file" accept=".bin">
    <button id="upBtn" onclick="uploadBin()">Subir firmware</button>
    <div class="bar" id="bar"><div class="fill" id="fill"></div></div>
    <div class="msg" id="upMsg"></div>
  </div>

  <div class="card">
    <button class="dan" onclick="if(confirm('¿Reiniciar la radio?'))post('/api/reboot','Reiniciando radio...')">Reiniciar radio</button>
  </div>

<script>
function showMsg(id, txt, ok){
  var el=document.getElementById(id);
  el.textContent=txt;
  el.className='msg '+(ok?'ok':'err');
}
function loadStatus(){
  fetch('/api/status').then(r=>r.json()).then(d=>{
    document.getElementById('ver').textContent='v'+d.version;
    document.getElementById('wifi').textContent=d.wifiConnected?(d.ssid+' ('+d.rssi+' dBm)'):('Desconectado'+(d.apActive?' [AP]':''));
    document.getElementById('ip').textContent=d.ip;
    document.getElementById('st').textContent=d.station;
    document.getElementById('sr').textContent=d.sampleRate?(d.sampleRate+' Hz'):'Detenido';
    document.getElementById('stcnt').textContent=d.stationCount+(d.stationsRemote?' (remota)':' (base)');
    document.getElementById('ota').textContent=d.otaStatus;
    if(typeof d.eqMode==='number'){
      document.getElementById('eqSel').value=String(d.eqMode);
    }
    if(!document.getElementById('ssid').value && d.savedSsid){
      document.getElementById('ssid').value=d.savedSsid;
    }
  }).catch(()=>{});
}
function post(url, info){
  showMsg('stMsg', info, true);
  fetch(url,{method:'POST'}).then(r=>r.text()).then(t=>{
    showMsg('stMsg', t, true);
    setTimeout(loadStatus, 2500);
  }).catch(()=>showMsg('stMsg','Error de comunicación',false));
}
function setEq(mode){
  var fd=new URLSearchParams();
  fd.append('mode', mode);
  fetch('/api/eq',{method:'POST',body:fd}).then(r=>r.text()).then(t=>{
    showMsg('stMsg', t, true);
  }).catch(()=>showMsg('stMsg','Error cambiando EQ',false));
}
function scanWifi(){
  var btn=document.getElementById('scanBtn');
  btn.disabled=true; btn.textContent='Escaneando...';
  fetch('/api/scan').then(r=>r.json()).then(list=>{
    var sel=document.getElementById('netSel');
    sel.innerHTML='<option value="">-- Selecciona una red --</option>';
    list.forEach(n=>{
      var o=document.createElement('option');
      o.value=n.ssid;
      o.textContent=n.ssid+' ('+n.rssi+' dBm)';
      sel.appendChild(o);
    });
    sel.style.display='block';
    btn.disabled=false; btn.textContent='Buscar redes Wi-Fi cercanas';
  }).catch(()=>{
    btn.disabled=false; btn.textContent='Buscar redes Wi-Fi cercanas';
    showMsg('wifiMsg','No se pudieron escanear redes',false);
  });
}
function saveWifi(){
  var ssid=document.getElementById('ssid').value.trim();
  var pass=document.getElementById('pass').value;
  if(!ssid){showMsg('wifiMsg','Introduce el nombre de la red Wi-Fi',false);return;}
  var fd=new URLSearchParams();
  fd.append('ssid',ssid); fd.append('pass',pass);
  fetch('/api/wifi',{method:'POST',body:fd}).then(r=>r.text()).then(t=>{
    showMsg('wifiMsg',t,true);
  }).catch(()=>showMsg('wifiMsg','Error guardando Wi-Fi',false));
}
function resetWifi(){
  if(!confirm('¿Volver a la red Wi-Fi original?')) return;
  fetch('/api/wifi/reset',{method:'POST'}).then(r=>r.text()).then(t=>{
    showMsg('wifiMsg',t,true);
  }).catch(()=>showMsg('wifiMsg','Error restaurando Wi-Fi',false));
}
function uploadBin(){
  var inp=document.getElementById('binFile');
  if(!inp.files.length){showMsg('upMsg','Selecciona un archivo firmware.bin primero',false);return;}
  var file=inp.files[0];
  var btn=document.getElementById('upBtn');
  btn.disabled=true;
  document.getElementById('bar').style.display='block';
  document.getElementById('fill').style.width='0%';
  showMsg('upMsg','Subiendo firmware, no apagues la radio...',true);
  var xhr=new XMLHttpRequest();
  xhr.open('POST','/api/upload',true);
  xhr.upload.onprogress=function(e){
    if(e.lengthComputable){
      var pct=Math.round((e.loaded/e.total)*100);
      document.getElementById('fill').style.width=pct+'%';
    }
  };
  xhr.onload=function(){
    btn.disabled=false;
    if(xhr.status===200){
      document.getElementById('fill').style.width='100%';
      showMsg('upMsg','Actualizado con éxito. Reiniciando radio...',true);
    }else{
      showMsg('upMsg','Error: '+xhr.responseText,false);
    }
  };
  xhr.onerror=function(){
    btn.disabled=false;
    showMsg('upMsg','Error de red durante la subida',false);
  };
  var fd=new FormData();
  fd.append('firmware',file,file.name);
  xhr.send(fd);
}
loadStatus();
setInterval(loadStatus, 10000);
</script>
</body>
</html>
)rawliteral";

} // namespace

void WebPortal::begin(ConfigStorage* cfg, const Callbacks& cbs) {
    if (m_started) return;
    m_cfg = cfg;
    m_cbs = cbs;

    m_server.on("/", HTTP_GET, [this]() { handleRoot(); });
    m_server.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    m_server.on("/api/scan", HTTP_GET, [this]() { handleScan(); });
    m_server.on("/api/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
    m_server.on("/api/wifi/reset", HTTP_POST, [this]() { handleResetWifi(); });
    m_server.on("/api/check-ota", HTTP_POST, [this]() { handleCheckOta(); });
    m_server.on("/api/sync-stations", HTTP_POST, [this]() { handleSyncStations(); });
    m_server.on("/api/eq", HTTP_POST, [this]() { handleSetEq(); });
    m_server.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
    m_server.on("/api/upload", HTTP_POST,
                [this]() { handleUploadFinish(); },
                [this]() { handleUploadData(); });

    // Captive portal endpoints comunes (Android / iOS / Windows)
    m_server.on("/generate_204", HTTP_GET, [this]() { handleRoot(); });
    m_server.on("/hotspot-detect.html", HTTP_GET, [this]() { handleRoot(); });
    m_server.on("/connecttest.txt", HTTP_GET, [this]() { handleRoot(); });
    m_server.onNotFound([this]() { handleNotFound(); });

    m_server.begin();
    m_started = true;
    Serial.println("[web] Servidor web local activo en puerto 80");
}

void WebPortal::loop() {
    if (!m_started) return;

    if (m_apActive) {
        m_dns.processNextRequest();
    }
    m_server.handleClient();

    if (m_rebootPending && (int32_t)(millis() - m_rebootAtMs) >= 0) {
        Serial.println("[web] Ejecutando reinicio programado...");
        delay(100);
        ESP.restart();
    }
}

void WebPortal::startRescueAp() {
    if (m_apActive) return;

    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(RESCUE_AP_SSID);
    delay(100);

    IPAddress apIp = WiFi.softAPIP();
    m_dns.start(53, "*", apIp);
    m_apActive = true;

    Serial.printf("[web] Portal de rescate AP activo: SSID='%s' IP=%s\n",
                  RESCUE_AP_SSID, apIp.toString().c_str());
}

void WebPortal::stopRescueAp() {
    if (!m_apActive) return;

    m_dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    m_apActive = false;
    Serial.println("[web] Portal de rescate AP desactivado");
}

void WebPortal::scheduleReboot(uint32_t delayMs) {
    m_rebootPending = true;
    m_rebootAtMs = millis() + delayMs;
}

void WebPortal::handleRoot() {
    m_server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void WebPortal::handleStatus() {
    JsonDocument doc;
    doc["version"]        = FW_VERSION;
    doc["wifiConnected"]  = WiFi.isConnected();
    doc["ssid"]           = WiFi.isConnected() ? WiFi.SSID() : String("");
    doc["savedSsid"]      = m_cfg ? String(m_cfg->wifiSsid()) : String("");
    doc["rssi"]           = WiFi.isConnected() ? (int)WiFi.RSSI() : 0;
    doc["ip"]             = WiFi.isConnected() ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
    doc["apActive"]       = m_apActive;
    doc["station"]        = m_cbs.getCurrentStationName ? m_cbs.getCurrentStationName() : "-";
    doc["stationCount"]   = stationsCount();
    doc["stationsRemote"] = stationsLoadedFromFs();
    doc["otaStatus"]      = m_cbs.getLastOtaStatus ? m_cbs.getLastOtaStatus() : "-";
    doc["eqMode"]         = m_cbs.getEqMode ? (int)m_cbs.getEqMode() : 2;
    doc["sampleRate"]     = m_cbs.getSampleRate ? (uint32_t)m_cbs.getSampleRate() : 0;
    doc["freeHeap"]       = (uint32_t)ESP.getFreeHeap();
    if (m_cbs.getAudioDiag) {
        AudioDiag diag;
        m_cbs.getAudioDiag(diag);
        doc["bufFilled"]  = diag.bufFilled;
        doc["bufFree"]    = diag.bufFree;
        doc["bufMin"]     = diag.bufMin;
        doc["bitRate"]    = diag.bitRate;
        doc["channels"]   = diag.channels;
        doc["bps"]        = diag.bps;
        doc["codec"]      = diag.codec ? diag.codec : "";
        doc["dspSamples"] = diag.dspSamples;
        doc["pcmPeak"]    = diag.pcmPeak;
        doc["outPeak"]    = diag.outPeak;
        doc["clipCount"]  = diag.clipCount;
        doc["volume"]     = diag.volume;
        doc["trimDb"]     = diag.trimDb;
        JsonArray logs = doc["audioLog"].to<JsonArray>();
        for (uint8_t i = 0; i < diag.logCount; ++i) {
            logs.add(diag.log[i]);
        }
    }

    String out;
    serializeJson(doc, out);
    m_server.send(200, "application/json", out);
}

void WebPortal::handleScan() {
    int n = WiFi.scanNetworks(false, false, false, 200);
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();

    // Deduplicar por SSID quedándonos con la mejor señal
    String seen[20];
    int seenCount = 0;

    for (int i = 0; i < n && seenCount < 20; ++i) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) continue;
        bool dup = false;
        for (int j = 0; j < seenCount; ++j) {
            if (seen[j] == s) { dup = true; break; }
        }
        if (dup) continue;
        seen[seenCount++] = s;

        JsonObject obj = arr.add<JsonObject>();
        obj["ssid"] = s;
        obj["rssi"] = WiFi.RSSI(i);
    }
    WiFi.scanDelete();

    String out;
    serializeJson(doc, out);
    m_server.send(200, "application/json", out);
}

void WebPortal::handleSaveWifi() {
    if (!m_cfg) {
        m_server.send(500, "text/plain", "Config no disponible");
        return;
    }
    String ssid = m_server.arg("ssid");
    String pass = m_server.arg("pass");
    ssid.trim();
    if (ssid.length() == 0 || ssid.length() > 64) {
        m_server.send(400, "text/plain", "SSID invalido");
        return;
    }

    m_cfg->setWifiCredentials(ssid, pass);
    m_server.send(200, "text/plain; charset=utf-8",
                  "Wi-Fi guardado (" + ssid + "). Reiniciando radio en 2 segundos...");
    scheduleReboot(1800);
}

void WebPortal::handleResetWifi() {
    if (!m_cfg) {
        m_server.send(500, "text/plain", "Config no disponible");
        return;
    }
    m_cfg->clearWifiCredentials();
    m_server.send(200, "text/plain; charset=utf-8",
                  "Wi-Fi original restaurado. Reiniciando radio...");
    scheduleReboot(1800);
}

void WebPortal::handleCheckOta() {
    if (!WiFi.isConnected()) {
        m_server.send(400, "text/plain; charset=utf-8", "Sin conexión Wi-Fi a Internet");
        return;
    }
    m_server.send(200, "text/plain; charset=utf-8",
                  "Comprobando actualización en GitHub...");
    if (m_cbs.onRequestOtaCheck) {
        m_cbs.onRequestOtaCheck();
    }
}

void WebPortal::handleSyncStations() {
    if (!WiFi.isConnected()) {
        m_server.send(400, "text/plain; charset=utf-8", "Sin conexión Wi-Fi a Internet");
        return;
    }
    m_server.send(200, "text/plain; charset=utf-8",
                  "Sincronizando lista de emisoras...");
    if (m_cbs.onRequestStationsSync) {
        m_cbs.onRequestStationsSync();
    }
}

void WebPortal::handleSetEq() {
    if (!m_server.hasArg("mode")) {
        m_server.send(400, "text/plain; charset=utf-8", "Falta parámetro mode");
        return;
    }
    int mode = m_server.arg("mode").toInt();
    if (mode < 0 || mode > 3) mode = 0;
    if (m_cbs.onSetEqMode) {
        m_cbs.onSetEqMode((uint8_t)mode);
    }
    static const char* kNames[4] = {
        "EQ 0: Plana (OFF)",
#if DSP_SUBTRACTIVE_EQ_ENABLED
        "EQ 1: Cálida (0 / -5 / -10 dB)",
        "EQ 2: Home Mini (0 / -8 / -3 dB)",
        "EQ 3: Voz clara (-10 / 0 / -3 dB)"
#else
        "EQ 1: Cálida suave (+4 / -2 / 0 dB)",
        "EQ 2: Home Mini (+6 / -4 / +1 dB)",
        "EQ 3: Graves fuerte (+6 / -6 / +2 dB)"
#endif
    };
    m_server.send(200, "text/plain; charset=utf-8", String("Aplicada ") + kNames[mode]);
}

void WebPortal::handleReboot() {
    m_server.send(200, "text/plain; charset=utf-8", "Reiniciando radio...");
    scheduleReboot(1000);
}

void WebPortal::handleUploadFinish() {
    if (m_uploadOk && !Update.hasError()) {
        if (m_cfg) m_cfg->setOtaPending(true);
        m_server.send(200, "text/plain; charset=utf-8", "OK");
        if (m_cbs.onWebOtaSuccess) m_cbs.onWebOtaSuccess();
        scheduleReboot(1200);
    } else {
        String err = Update.errorString();
        m_server.send(500, "text/plain; charset=utf-8", err.length() ? err : "Error OTA");
        if (m_cbs.onWebOtaError) m_cbs.onWebOtaError(err.length() ? err.c_str() : "Upload Fail");
    }
    m_uploadInProgress = false;
}

void WebPortal::handleUploadData() {
    HTTPUpload& upload = m_server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        Serial.printf("[web-ota] Iniciando subida: %s\n", upload.filename.c_str());
        m_uploadInProgress = true;
        m_uploadOk = false;
        m_uploadWritten = 0;
        m_uploadTotal = (size_t)m_server.header("Content-Length").toInt();
        m_lastPct = 255;

        if (m_cbs.onWebOtaStart) m_cbs.onWebOtaStart();

        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            Serial.printf("[web-ota] Update.begin fallo: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.isRunning()) {
            size_t w = Update.write(upload.buf, upload.currentSize);
            if (w != upload.currentSize) {
                Serial.printf("[web-ota] Update.write fallo: %s\n", Update.errorString());
                Update.abort();
            } else {
                m_uploadWritten += w;
                if (m_uploadTotal > 0) {
                    uint8_t pct = (uint8_t)((m_uploadWritten * 100UL) / m_uploadTotal);
                    if (pct > 99) pct = 99;
                    if (pct != m_lastPct && (pct % 10 == 0)) {
                        m_lastPct = pct;
                        if (m_cbs.onWebOtaProgress) {
                            m_cbs.onWebOtaProgress((unsigned int)m_uploadWritten, (unsigned int)m_uploadTotal);
                        }
                    }
                }
            }
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            m_uploadOk = true;
            Serial.printf("[web-ota] Completado (%u bytes)\n", (unsigned)upload.totalSize);
        } else {
            m_uploadOk = false;
            Serial.printf("[web-ota] Update.end fallo: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        m_uploadOk = false;
        m_uploadInProgress = false;
        if (m_cbs.onWebOtaError) m_cbs.onWebOtaError("Aborted");
    }
}

void WebPortal::handleNotFound() {
    if (m_apActive) {
        // Redirigir cualquier petición al portal cautivo
        m_server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
        m_server.send(302, "text/plain", "");
        return;
    }
    m_server.send(404, "text/plain", "Not found");
}
