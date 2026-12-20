#include "web_portal.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WiFi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// ==========================================
// WEBAPP MOBILE-FIRST STILE BRAUN (PROGMEM)
// ==========================================
static const char WEBAPP_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Desk Clock</title>
<style>
:root{--bg:#F4F1EA;--card:#FFFFFF;--sub:#EAE4DA;--bd:#DDD8CE;--txt:#1C1C1E;--mut:#7A7872;--acc:#E6601A;--ok:#2E9E5B}
body.dark{--bg:#0F1114;--card:#1B1E24;--sub:#262A32;--bd:#2E333D;--txt:#F5F4F0;--mut:#8E929B;--acc:#FF8C1A;--ok:#3FD078}
*{box-sizing:border-box;margin:0;padding:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
body{background:var(--bg);color:var(--txt);padding:16px;max-width:520px;margin:0 auto;transition:background .2s,color .2s}
.hdr{display:flex;justify-content:space-between;align-items:center;margin-bottom:14px}
.brand{display:flex;align-items:center;gap:8px;font-weight:700;letter-spacing:.04em;font-size:15px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--acc)}
.pill{font-size:12px;padding:4px 10px;border-radius:99px;background:var(--card);border:1px solid var(--bd);color:var(--mut)}
.card{background:var(--card);border:1px solid var(--bd);border-radius:18px;padding:16px;margin-bottom:12px;box-shadow:0 2px 6px rgba(0,0,0,.04)}
.card h2{font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:var(--mut);margin-bottom:12px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.stat{background:var(--sub);border-radius:14px;padding:12px;text-align:center}
.stat .v{font-size:22px;font-weight:700;margin-top:2px}
.stat .k{font-size:11px;color:var(--mut);text-transform:uppercase;letter-spacing:.06em}
.row{display:flex;justify-content:space-between;align-items:center;gap:10px;margin-bottom:10px}
.row:last-child{margin-bottom:0}
label{font-size:14px;color:var(--txt)}
input[type=text],input[type=url],input[type=password],input[type=number],input[type=time],select{
  background:var(--sub);color:var(--txt);border:1px solid var(--bd);border-radius:10px;padding:8px 10px;font-size:14px;width:100%
}
input[type=range]{width:100%;accent-color:var(--acc)}
input[type=color]{width:48px;height:36px;border:none;border-radius:10px;background:none;cursor:pointer}
input[type=checkbox]{width:20px;height:20px;accent-color:var(--acc)}
.btn{display:inline-block;text-align:center;text-decoration:none;background:var(--acc);color:#fff;border:none;border-radius:12px;padding:10px 14px;font-weight:600;font-size:14px;cursor:pointer;width:100%}
.btn.sec{background:var(--sub);color:var(--txt);border:1px solid var(--bd)}
.btn:active{opacity:.85}
.toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:var(--txt);color:var(--bg);padding:10px 16px;border-radius:99px;font-size:13px;opacity:0;pointer-events:none;transition:opacity .25s;z-index:99}
.toast.show{opacity:1}
.small{font-size:12px;color:var(--mut);margin-top:6px}
</style>
</head>
<body>
<div class="hdr">
  <div class="brand"><span class="dot"></span>DESK CLOCK</div>
  <div class="pill" id="netBadge">Connessione...</div>
</div>

<div class="card">
  <h2>Stato Live</h2>
  <div class="grid2">
    <div class="stat"><div class="k">Ora</div><div class="v" id="stTime">--:--</div></div>
    <div class="stat"><div class="k">Pomodoro</div><div class="v" id="stPomo">25:00</div></div>
    <div class="stat"><div class="k">Stanza</div><div class="v" id="stRoom">--.-° / --%</div></div>
    <div class="stat"><div class="k" id="stCity">Meteo</div><div class="v" id="stWeather">--.-°</div></div>
  </div>
  <div class="grid2" style="margin-top:10px">
    <button class="btn" onclick="doAction('pomo_toggle')">Start / Pausa</button>
    <button class="btn sec" onclick="doAction('pomo_reset')">Reset Timer</button>
  </div>
  <div class="grid2" style="margin-top:8px">
    <button class="btn sec" onclick="doAction('breath_start')">Respiro 4-4-4-4</button>
    <button class="btn sec" onclick="doAction('speedtest')">Speedtest Rete</button>
  </div>
  <p class="small" id="stSpeed">Speedtest: pronto</p>
</div>

<div class="card">
  <h2>Statistiche 7 Giorni (LittleFS)</h2>
  <div class="grid2">
    <div class="stat"><div class="k">Pomodoro Oggi</div><div class="v" id="stPomoDay">0</div></div>
    <div class="stat"><div class="k">Pomodoro 7g</div><div class="v" id="stPomoWeek">0</div></div>
    <div class="stat"><div class="k">Temp Media 7g</div><div class="v" id="stAvgT">--.-°</div></div>
    <div class="stat"><div class="k">Umidità Media 7g</div><div class="v" id="stAvgH">--%</div></div>
  </div>
  <div style="margin-top:10px">
    <a class="btn sec" href="/api/stats.csv">Scarica Storico CSV (7 Giorni)</a>
  </div>
  <p class="small" id="stFsInfo">Archivio LittleFS</p>
</div>

<div class="card">
  <h2>Luci LED, Wind-Down &amp; Notte</h2>
  <div class="row"><label>Preset (13 LED)</label>
    <select id="ledPreset" style="max-width:190px">
      <option value="0">Caldo Braun</option>
      <option value="1">Focus Arancio</option>
      <option value="2">Relax Blu</option>
      <option value="3">Arcobaleno</option>
      <option value="4">Custom Web</option>
      <option value="5">Spento</option>
      <option value="6">Respiro</option>
      <option value="7">Cometa</option>
      <option value="8">Camino</option>
      <option value="9">Aurora</option>
      <option value="10">Tramonto</option>
      <option value="11">Scintillio</option>
      <option value="12">Onda Colore</option>
    </select>
  </div>
  <div class="row"><label>Colore Custom</label><input type="color" id="ledColor" value="#FFAF50"></div>
  <div class="row"><label>Luminosità LED (<span id="ledBriVal">70</span>/180)</label></div>
  <div class="row"><input type="range" id="ledBri" min="5" max="180" value="70" oninput="ledBriVal.textContent=this.value"></div>
  <div class="row"><label>Modalità Notte (LED + Suoni OFF)</label><input type="checkbox" id="nightEn"></div>
  <div class="row"><label>Tramonto Wind-Down (30m prima)</label><input type="checkbox" id="windDownEn"></div>
  <div class="grid2">
    <div><label class="small">Inizio Notte (ora)</label><input type="number" id="nightStart" min="0" max="23" value="23"></div>
    <div><label class="small">Fine Notte (ora)</label><input type="number" id="nightEnd" min="0" max="23" value="7"></div>
  </div>
</div>

<div class="card">
  <h2>Sveglia &amp; Pomodoro</h2>
  <div class="row"><label>Sveglia Attiva</label><input type="checkbox" id="alarmEn"></div>
  <div class="row"><label>Orario Sveglia</label><input type="time" id="alarmTime" value="07:30" style="max-width:140px"></div>
  <div class="row"><label>Durata Pomodoro (min)</label><input type="number" id="pomoMin" min="5" max="60" value="25" style="max-width:100px"></div>
  <button class="btn sec" id="btnStopAlarm" style="display:none;margin-top:8px" onclick="doAction('alarm_stop')">Spegni Sveglia</button>
</div>

<div class="card">
  <h2>Meteo Open-Meteo</h2>
  <div class="row"><label>Città</label><input type="text" id="wCity" maxlength="23" style="max-width:200px"></div>
  <div class="grid2">
    <div><label class="small">Latitudine</label><input type="number" step="0.0001" id="wLat"></div>
    <div><label class="small">Longitudine</label><input type="number" step="0.0001" id="wLon"></div>
  </div>
</div>

<div class="card">
  <h2>Webhook IoT (Home Assistant / HTTP)</h2>
  <div class="row"><input type="url" id="webhookUrl" maxlength="128" placeholder="http://192.168.1.x:8123/api/webhook/..."></div>
  <div class="row"><label>Invia su Avvio Pomodoro</label><input type="checkbox" id="whPomoStart"></div>
  <div class="row"><label>Invia su Fine Pomodoro</label><input type="checkbox" id="whPomoEnd"></div>
  <div class="row"><label>Invia su Avvio Sveglia</label><input type="checkbox" id="whAlarm"></div>
</div>

<div class="card">
  <h2>Sistema &amp; Display</h2>
  <div class="row"><label>Tema Scuro</label><input type="checkbox" id="darkMode"></div>
  <div class="row"><label>Buzzer Attivo</label><input type="checkbox" id="buzzerEn"></div>
  <div class="row"><label>Suono Sveglia</label>
    <select id="buzzerTone" style="max-width:170px">
      <option value="0">Classico</option>
      <option value="1">Doppio Beep</option>
      <option value="2">Sveglia Digital</option>
      <option value="3">Crescente</option>
      <option value="4">Dolce Melodia</option>
      <option value="5">Sirena</option>
    </select>
  </div>
  <div class="row"><label>Auto-Sleep Schermo</label>
    <select id="scrTimeout" style="max-width:140px">
      <option value="0">30s</option>
      <option value="1">1 min</option>
      <option value="2">2 min</option>
      <option value="3">5 min</option>
      <option value="4">10 min</option>
      <option value="5">Mai</option>
    </select>
  </div>
  <div class="row"><label>Luminosità Auto (LDR)</label><input type="checkbox" id="autoBri"></div>
  <div class="row"><label>Luminosità Manuale (<span id="manBriVal">190</span>)</label></div>
  <div class="row"><input type="range" id="manBri" min="25" max="255" value="190" oninput="manBriVal.textContent=this.value"></div>
  <div class="row"><label>Rotazione Display</label>
    <select id="tftRot" style="max-width:140px"><option value="1">Standard (1)</option><option value="3">Capovolto (3)</option></select>
  </div>
</div>

<div class="card">
  <h2>Wi-Fi</h2>
  <div class="row"><label>SSID</label><input type="text" id="wifiSsid" maxlength="32" style="max-width:220px"></div>
  <div class="row"><label>Password</label><input type="password" id="wifiPass" maxlength="64" placeholder="Lascia vuoto per non cambiare" style="max-width:220px"></div>
  <p class="small">Se cambi il Wi-Fi la sveglia si riavvierà automaticamente.</p>
</div>

<button class="btn" style="margin-bottom:12px" onclick="saveSettings()">Salva Impostazioni</button>

<div class="card">
  <h2>Backup &amp; Ripristino Configurazione</h2>
  <div class="grid2">
    <a class="btn sec" href="/api/backup">Scarica Backup .json</a>
    <button class="btn sec" onclick="$('restoreFile').click()">Ripristina .json</button>
  </div>
  <input type="file" id="restoreFile" accept=".json,application/json" style="display:none" onchange="uploadBackup(this)">
  <p class="small">Salva o ripristina tutte le preferenze NVS (la password Wi-Fi non viene esportata in chiaro).</p>
</div>

<div class="card">
  <h2>Aggiornamento Firmware (OTA)</h2>
  <form method="POST" action="/update" enctype="multipart/form-data" id="otaForm">
    <input type="file" name="update" accept=".bin" required style="margin-bottom:10px;width:100%">
    <button class="btn sec" type="submit">Carica Firmware .bin</button>
  </form>
  <p class="small">Da Arduino IDE: Sketch &rarr; Esporta binario compilato (.bin).</p>
</div>

<div class="toast" id="toast">Salvato!</div>

<script>
const $=id=>document.getElementById(id);
let loaded=false;
function showToast(m){const t=$('toast');t.textContent=m;t.classList.add('show');setTimeout(()=>t.classList.remove('show'),2400);}
function rgbToHex(r,g,b){return '#'+[r,g,b].map(x=>x.toString(16).padStart(2,'0')).join('');}
function hexToRgb(h){const n=parseInt(h.slice(1),16);return[(n>>16)&255,(n>>8)&255,n&255];}

async function pollStats(){
  try{
    const r=await fetch('/api/stats');
    const s=await r.json();
    $('stPomoDay').textContent=s.pomoToday;
    $('stPomoWeek').textContent=s.pomoWeek+' ('+s.pomoMinWeek+'m)';
    $('stAvgT').textContent=s.hasClimate?(s.avgTemp7d.toFixed(1)+'°'):'--.-°';
    $('stAvgH').textContent=s.hasClimate?(Math.round(s.avgHum7d)+'%'):'--%';
    $('stFsInfo').textContent=(s.fsMounted?'LittleFS attivo':'Solo RAM (verifica Partition Scheme)')+' • '+s.hourlySamples+'/168 ore registrate';
  }catch(e){}
}

async function poll(){
  try{
    const r=await fetch('/api/status');
    const d=await r.json();
    document.body.classList.toggle('dark',!!d.cfg.darkMode);
    $('netBadge').textContent=d.apMode?('AP '+d.ip):(d.wifiConnected?d.ip:'Offline');
    $('stTime').textContent=d.time+(d.windDown?' 🌇':(d.nightActive?' 🌙':''));
    $('stPomo').textContent=d.pomo+(d.pomoRunning?' *':'');
    $('stRoom').textContent=d.sensorValid?(d.temp.toFixed(1)+'° / '+Math.round(d.hum)+'%'):'--.-° / --%';
    $('stCity').textContent=d.cfg.weatherCity||'Meteo';
    $('stWeather').textContent=d.weatherValid?(d.weatherTemp.toFixed(1)+'° '+d.weatherDesc):(d.weatherDesc||'--.-°');
    $('stSpeed').textContent=d.stPhase===3?('Speed: '+d.stMbps.toFixed(1)+' Mbps | Ping '+d.stPing+'ms'):('Speedtest: '+d.stMsg);
    $('btnStopAlarm').style.display=d.alarmRinging?'block':'none';

    if(!loaded){
      loaded=true;
      const c=d.cfg;
      $('ledPreset').value=c.ledPreset;
      $('ledColor').value=rgbToHex(c.ledR,c.ledG,c.ledB);
      $('ledBri').value=c.ledBri; $('ledBriVal').textContent=c.ledBri;
      $('nightEn').checked=c.nightEn;
      $('windDownEn').checked=c.windDownEn;
      $('nightStart').value=c.nightStart;
      $('nightEnd').value=c.nightEnd;
      $('alarmEn').checked=c.alarmEn;
      $('alarmTime').value=String(c.alarmH).padStart(2,'0')+':'+String(c.alarmM).padStart(2,'0');
      $('pomoMin').value=c.pomoMin;
      $('wCity').value=c.weatherCity;
      $('wLat').value=c.weatherLat;
      $('wLon').value=c.weatherLon;
      $('webhookUrl').value=c.webhookUrl||'';
      $('whPomoStart').checked=!!c.whPomoStart;
      $('whPomoEnd').checked=!!c.whPomoEnd;
      $('whAlarm').checked=!!c.whAlarm;
      $('darkMode').checked=c.darkMode;
      $('buzzerEn').checked=c.buzzerEn;
      $('buzzerTone').value=c.buzzerTone||0;
      $('scrTimeout').value=(c.scrTimeout!==undefined)?c.scrTimeout:1;
      $('autoBri').checked=c.autoBri;
      $('manBri').value=c.manBri; $('manBriVal').textContent=c.manBri;
      $('tftRot').value=c.tftRot;
      $('wifiSsid').value=c.wifiSsid;
    }
  }catch(e){}
}

async function saveSettings(){
  const [r,g,b]=hexToRgb($('ledColor').value);
  const [ah,am]=$('alarmTime').value.split(':').map(Number);
  const body={
    ledPreset:Number($('ledPreset').value),
    ledR:r,ledG:g,ledB:b,
    ledBri:Number($('ledBri').value),
    nightEn:$('nightEn').checked,
    windDownEn:$('windDownEn').checked,
    nightStart:Number($('nightStart').value),
    nightEnd:Number($('nightEnd').value),
    alarmEn:$('alarmEn').checked,
    alarmH:ah||0,alarmM:am||0,
    pomoMin:Number($('pomoMin').value),
    weatherCity:$('wCity').value,
    weatherLat:Number($('wLat').value),
    weatherLon:Number($('wLon').value),
    webhookUrl:$('webhookUrl').value.trim(),
    whPomoStart:$('whPomoStart').checked,
    whPomoEnd:$('whPomoEnd').checked,
    whAlarm:$('whAlarm').checked,
    darkMode:$('darkMode').checked,
    buzzerEn:$('buzzerEn').checked,
    buzzerTone:Number($('buzzerTone').value),
    scrTimeout:Number($('scrTimeout').value),
    autoBri:$('autoBri').checked,
    manBri:Number($('manBri').value),
    tftRot:Number($('tftRot').value),
    wifiSsid:$('wifiSsid').value,
    wifiPass:$('wifiPass').value
  };
  try{
    const res=await fetch('/api/settings',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
    if(res.ok){
      const j=await res.json();
      showToast(j.reboot?'Wi-Fi salvato! Riavvio...':'Impostazioni salvate!');
      $('wifiPass').value='';
      poll();
    }else showToast('Errore salvataggio');
  }catch(e){showToast('Errore rete');}
}

async function uploadBackup(inp){
  if(!inp.files||!inp.files[0])return;
  try{
    const txt=await inp.files[0].text();
    const res=await fetch('/api/restore',{method:'POST',headers:{'Content-Type':'application/json'},body:txt});
    if(res.ok){
      loaded=false;
      showToast('Backup ripristinato!');
      poll();
    }else showToast('File JSON non valido');
  }catch(e){showToast('Errore ripristino');}
  inp.value='';
}

async function doAction(act){
  try{
    await fetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({action:act})});
    showToast('Comando inviato');
    setTimeout(()=>{poll();pollStats();},300);
  }catch(e){}
}

poll();
pollStats();
setInterval(poll,3000);
setInterval(pollStats,15000);
</script>
</body>
</html>
)rawliteral";

WebPortal::WebPortal()
    : _server(80),
      _cfg(nullptr),
      _cfgMgr(nullptr),
      _statsMgr(nullptr),
      _apMode(false),
      _started(false),
      _rebootPending(false),
      _rebootAtMs(0),
      _otaError(false) {
  memset(&_live, 0, sizeof(_live));
  memset(&_flags, 0, sizeof(_flags));
}

void WebPortal::begin(AppConfig* cfg, ConfigManager* cfgMgr, StatsLogger* statsMgr) {
  _cfg = cfg;
  _cfgMgr = cfgMgr;
  _statsMgr = statsMgr;
}

void WebPortal::registerRoutes() {
  if (_started) return;

  _server.on("/", HTTP_GET, [this]() { handleRoot(); });
  _server.on("/api/status", HTTP_GET, [this]() { handleApiStatus(); });
  _server.on("/api/settings", HTTP_POST, [this]() { handleApiSettings(); });
  _server.on("/api/action", HTTP_POST, [this]() { handleApiAction(); });
  _server.on("/api/stats", HTTP_GET, [this]() { handleApiStats(); });
  _server.on("/api/stats.csv", HTTP_GET, [this]() { handleApiStatsCsv(); });
  _server.on("/api/backup", HTTP_GET, [this]() { handleApiBackup(); });
  _server.on("/api/restore", HTTP_POST, [this]() { handleApiRestore(); });
  _server.on("/update", HTTP_GET, [this]() { handleUpdatePage(); });
  _server.on("/update", HTTP_POST,
             [this]() { handleUpdateDone(); },
             [this]() { handleUpdateUpload(); });

  // Captive portal probe URLs
  _server.on("/generate_204", HTTP_GET, [this]() { handleRoot(); });
  _server.on("/hotspot-detect.html", HTTP_GET, [this]() { handleRoot(); });
  _server.on("/connecttest.txt", HTTP_GET, [this]() { handleRoot(); });

  _server.onNotFound([this]() { handleNotFound(); });

  _server.begin();
  _started = true;
}

void WebPortal::startStationMode() {
  _apMode = false;
  MDNS.end();
  if (MDNS.begin("deskclock")) {
    MDNS.addService("http", "tcp", 80);
  }
  registerRoutes();
}

void WebPortal::startCaptivePortal() {
  _apMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP("DeskClock-Setup");
  _dns.start(53, "*", WiFi.softAPIP());
  registerRoutes();
}

void WebPortal::update(unsigned long now, const PortalLiveStatus& live) {
  _live = live;
  if (_apMode) {
    _dns.processNextRequest();
  }
  if (_started) {
    _server.handleClient();
  }
  if (_rebootPending && (now - _rebootAtMs >= 1200UL)) {
    ESP.restart();
  }
}

PortalChangeFlags WebPortal::consumeChanges() {
  PortalChangeFlags copy = _flags;
  memset(&_flags, 0, sizeof(_flags));
  return copy;
}

void WebPortal::handleRoot() {
  _server.send_P(200, "text/html", WEBAPP_HTML);
}

void WebPortal::handleUpdatePage() {
  handleRoot();
}

void WebPortal::handleApiStatus() {
  if (!_cfg) {
    _server.send(500, "application/json", "{\"err\":\"no_cfg\"}");
    return;
  }

  JsonDocument doc;
  doc["wifiConnected"] = _live.wifiConnected;
  doc["apMode"]        = _live.apMode;
  doc["ip"]            = _live.ipStr;

  char timeBuf[8];
  if (_live.hasValidTime) {
    snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u", _live.hour, _live.minute);
  } else {
    snprintf(timeBuf, sizeof(timeBuf), "--:--");
  }
  doc["time"] = timeBuf;

  char pomoBuf[8];
  snprintf(pomoBuf, sizeof(pomoBuf), "%02d:%02d",
           _live.pomoSecondsLeft / 60, _live.pomoSecondsLeft % 60);
  doc["pomo"]         = pomoBuf;
  doc["pomoRunning"]  = _live.pomoRunning;
  doc["alarmRinging"] = _live.alarmRinging;
  doc["nightActive"]  = _live.nightActive;
  doc["windDown"]     = _live.windDownActive;

  doc["sensorValid"]  = _live.sensorValid;
  doc["temp"]         = _live.tempC;
  doc["hum"]          = _live.humPct;

  doc["weatherValid"] = _live.weather.valid;
  doc["weatherTemp"]  = _live.weather.tempCurrent;
  doc["weatherMin"]   = _live.weather.tempMin;
  doc["weatherMax"]   = _live.weather.tempMax;
  doc["weatherDesc"]  = _live.weather.desc;
  doc["stPhase"]      = (uint8_t)_live.speedtest.phase;
  doc["stMbps"]       = _live.speedtest.downloadMbps;
  doc["stPing"]       = _live.speedtest.pingMs;
  doc["stMsg"]        = _live.speedtest.statusMsg;

  JsonObject c = doc["cfg"].to<JsonObject>();
  c["darkMode"]    = _cfg->darkMode;
  c["buzzerEn"]    = _cfg->buzzerEnabled;
  c["buzzerTone"]  = _cfg->buzzerTone;
  c["scrTimeout"]  = _cfg->screenTimeout;
  c["autoBri"]     = _cfg->autoBrightness;
  c["manBri"]      = _cfg->manualBrightness;
  c["tftRot"]      = _cfg->tftRotation;
  c["ledPreset"]   = _cfg->ledPreset;
  c["ledBri"]      = _cfg->ledBrightness;
  c["ledR"]        = _cfg->ledCustomR;
  c["ledG"]        = _cfg->ledCustomG;
  c["ledB"]        = _cfg->ledCustomB;
  c["nightEn"]     = _cfg->nightModeEnabled;
  c["windDownEn"]  = _cfg->windDownEnabled;
  c["nightStart"]  = _cfg->nightStartHour;
  c["nightEnd"]    = _cfg->nightEndHour;
  c["pomoMin"]     = _cfg->pomoMinutes;
  c["alarmEn"]     = _cfg->alarmEnabled;
  c["alarmH"]      = _cfg->alarmHour;
  c["alarmM"]      = _cfg->alarmMinute;
  c["weatherLat"]  = _cfg->weatherLat;
  c["weatherLon"]  = _cfg->weatherLon;
  c["weatherCity"] = _cfg->weatherCity;
  c["webhookUrl"]  = _cfg->webhookUrl;
  c["whPomoStart"] = _cfg->whPomoStart;
  c["whPomoEnd"]   = _cfg->whPomoEnd;
  c["whAlarm"]     = _cfg->whAlarmStart;
  c["wifiSsid"]    = _cfg->wifiSsid;

  static char out[1600];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiSettings() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false}");
    return;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, _server.arg("plain"));
  if (err) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"bad_json\"}");
    return;
  }

  bool wifiChanged = false;
  bool weatherChanged = false;
  bool rotChanged = false;

  if (doc["darkMode"].is<bool>())   _cfg->darkMode = doc["darkMode"].as<bool>();
  if (doc["buzzerEn"].is<bool>())   _cfg->buzzerEnabled = doc["buzzerEn"].as<bool>();
  if (doc["buzzerTone"].is<int>()) {
    const int bt = doc["buzzerTone"].as<int>();
    if (bt >= 0 && bt < BUZZ_TONE_COUNT) _cfg->buzzerTone = (uint8_t)bt;
  }
  if (doc["scrTimeout"].is<int>()) {
    const int st = doc["scrTimeout"].as<int>();
    if (st >= 0 && st < SCR_TO_COUNT) _cfg->screenTimeout = (uint8_t)st;
  }
  if (doc["autoBri"].is<bool>())    _cfg->autoBrightness = doc["autoBri"].as<bool>();
  if (doc["manBri"].is<int>())      _cfg->manualBrightness = (uint8_t)constrain(doc["manBri"].as<int>(), 20, 255);

  if (doc["tftRot"].is<int>()) {
    const uint8_t newRot = (doc["tftRot"].as<int>() == 3) ? 3 : 1;
    if (newRot != _cfg->tftRotation) {
      _cfg->tftRotation = newRot;
      rotChanged = true;
    }
  }

  if (doc["ledPreset"].is<int>()) {
    const int p = doc["ledPreset"].as<int>();
    if (p >= 0 && p < LED_PRESET_COUNT) _cfg->ledPreset = (uint8_t)p;
  }
  if (doc["ledBri"].is<int>()) _cfg->ledBrightness = (uint8_t)constrain(doc["ledBri"].as<int>(), 5, LED_MAX_SAFE_BRIGHTNESS);
  if (doc["ledR"].is<int>())   _cfg->ledCustomR = (uint8_t)constrain(doc["ledR"].as<int>(), 0, 255);
  if (doc["ledG"].is<int>())   _cfg->ledCustomG = (uint8_t)constrain(doc["ledG"].as<int>(), 0, 255);
  if (doc["ledB"].is<int>())   _cfg->ledCustomB = (uint8_t)constrain(doc["ledB"].as<int>(), 0, 255);

  if (doc["nightEn"].is<bool>())    _cfg->nightModeEnabled = doc["nightEn"].as<bool>();
  if (doc["windDownEn"].is<bool>()) _cfg->windDownEnabled = doc["windDownEn"].as<bool>();
  if (doc["nightStart"].is<int>())  _cfg->nightStartHour = (uint8_t)(constrain(doc["nightStart"].as<int>(), 0, 23));
  if (doc["nightEnd"].is<int>())    _cfg->nightEndHour = (uint8_t)(constrain(doc["nightEnd"].as<int>(), 0, 23));

  if (doc["pomoMin"].is<int>()) {
    const uint8_t pm = (uint8_t)constrain(doc["pomoMin"].as<int>(), 5, 60);
    if (pm != _cfg->pomoMinutes) {
      _cfg->pomoMinutes = pm;
      _flags.pomoResetRequested = true;
    }
  }

  if (doc["alarmEn"].is<bool>()) _cfg->alarmEnabled = doc["alarmEn"].as<bool>();
  if (doc["alarmH"].is<int>())   _cfg->alarmHour = (uint8_t)constrain(doc["alarmH"].as<int>(), 0, 23);
  if (doc["alarmM"].is<int>())   _cfg->alarmMinute = (uint8_t)constrain(doc["alarmM"].as<int>(), 0, 59);

  if (doc["weatherLat"].is<float>() && doc["weatherLon"].is<float>()) {
    const float lat = doc["weatherLat"].as<float>();
    const float lon = doc["weatherLon"].as<float>();
    if (fabsf(lat - _cfg->weatherLat) > 0.0005f || fabsf(lon - _cfg->weatherLon) > 0.0005f) {
      _cfg->weatherLat = lat;
      _cfg->weatherLon = lon;
      weatherChanged = true;
    }
  }
  if (doc["weatherCity"].is<const char*>()) {
    const char* city = doc["weatherCity"].as<const char*>();
    if (city && city[0]) {
      strncpy(_cfg->weatherCity, city, sizeof(_cfg->weatherCity) - 1);
      _cfg->weatherCity[sizeof(_cfg->weatherCity) - 1] = '\0';
    }
  }

  if (doc["webhookUrl"].is<const char*>()) {
    const char* wh = doc["webhookUrl"].as<const char*>();
    if (wh) {
      strncpy(_cfg->webhookUrl, wh, sizeof(_cfg->webhookUrl) - 1);
      _cfg->webhookUrl[sizeof(_cfg->webhookUrl) - 1] = '\0';
    }
  }
  if (doc["whPomoStart"].is<bool>()) _cfg->whPomoStart = doc["whPomoStart"].as<bool>();
  if (doc["whPomoEnd"].is<bool>())   _cfg->whPomoEnd = doc["whPomoEnd"].as<bool>();
  if (doc["whAlarm"].is<bool>())     _cfg->whAlarmStart = doc["whAlarm"].as<bool>();

  if (doc["wifiSsid"].is<const char*>()) {
    const char* newSsid = doc["wifiSsid"].as<const char*>();
    if (newSsid && newSsid[0] && strcmp(newSsid, _cfg->wifiSsid) != 0) {
      strncpy(_cfg->wifiSsid, newSsid, sizeof(_cfg->wifiSsid) - 1);
      _cfg->wifiSsid[sizeof(_cfg->wifiSsid) - 1] = '\0';
      wifiChanged = true;
    }
  }
  if (doc["wifiPass"].is<const char*>()) {
    const char* newPass = doc["wifiPass"].as<const char*>();
    if (newPass && newPass[0] && strcmp(newPass, _cfg->wifiPass) != 0) {
      strncpy(_cfg->wifiPass, newPass, sizeof(_cfg->wifiPass) - 1);
      _cfg->wifiPass[sizeof(_cfg->wifiPass) - 1] = '\0';
      wifiChanged = true;
    }
  }

  _cfgMgr->save(*_cfg);

  _flags.settingsChanged = true;
  _flags.wifiChanged     |= wifiChanged;
  _flags.weatherChanged  |= weatherChanged;
  _flags.rotationChanged |= rotChanged;

  if (wifiChanged) {
    _rebootPending = true;
    _rebootAtMs = millis();
  }

  char resp[64];
  snprintf(resp, sizeof(resp), "{\"ok\":true,\"reboot\":%s}", wifiChanged ? "true" : "false");
  _server.send(200, "application/json", resp);
}

void WebPortal::handleApiAction() {
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, _server.arg("plain"));
  if (err) {
    _server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  const char* act = doc["action"] | "";
  if (strcmp(act, "pomo_toggle") == 0) {
    _flags.pomoToggleRequested = true;
  } else if (strcmp(act, "pomo_reset") == 0) {
    _flags.pomoResetRequested = true;
  } else if (strcmp(act, "alarm_stop") == 0) {
    _flags.alarmStopRequested = true;
  } else if (strcmp(act, "weather_refresh") == 0) {
    _flags.weatherChanged = true;
  } else if (strcmp(act, "speedtest") == 0) {
    _flags.speedtestRequested = true;
  } else if (strcmp(act, "breath_start") == 0) {
    _flags.breathStartRequested = true;
  }
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleApiStats() {
  if (!_statsMgr) {
    _server.send(500, "application/json", "{\"err\":\"no_stats\"}");
    return;
  }
  const uint32_t todayKey = StatsLogger::makeDayKey(
      _live.hasValidTime, _live.fullYear, _live.month1to12, _live.mday);
  static char out[768];
  _statsMgr->writeStatsJson(todayKey, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiStatsCsv() {
  if (!_statsMgr) {
    _server.send(500, "text/plain", "Stats unavailable");
    return;
  }
  // Streaming chunked riga per riga: zero picchi di RAM
  _statsMgr->streamCsv(_server);
}

void WebPortal::handleApiBackup() {
  if (!_cfg) {
    _server.send(500, "application/json", "{\"err\":\"no_cfg\"}");
    return;
  }
  static char out[1408];
  ConfigManager::exportBackupJson(*_cfg, out, sizeof(out));
  _server.sendHeader("Content-Disposition", "attachment; filename=\"deskclock_config.json\"");
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiRestore() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false}");
    return;
  }
  bool wifiChg = false, weatherChg = false, rotChg = false;
  if (!ConfigManager::importBackupJson(_server.arg("plain").c_str(), *_cfg,
                                       wifiChg, weatherChg, rotChg)) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"invalid_backup\"}");
    return;
  }

  _cfgMgr->save(*_cfg);
  _flags.settingsChanged = true;
  _flags.wifiChanged     |= wifiChg;
  _flags.weatherChanged  |= weatherChg;
  _flags.rotationChanged |= rotChg;
  _flags.pomoResetRequested = true;

  if (wifiChg) {
    _rebootPending = true;
    _rebootAtMs = millis();
  }
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleUpdateUpload() {
  HTTPUpload& upload = _server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    _otaError = false;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      _otaError = true;
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!_otaError) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        _otaError = true;
      }
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!_otaError) {
      if (!Update.end(true)) {
        _otaError = true;
      }
    }
  }
}

void WebPortal::handleUpdateDone() {
  _server.sendHeader("Connection", "close");
  if (!_otaError && !Update.hasError()) {
    _server.send(200, "text/html",
                 "<html><body style='font-family:sans-serif;text-align:center;padding:40px'>"
                 "<h2>Aggiornamento completato!</h2><p>Riavvio in corso...</p>"
                 "<script>setTimeout(()=>location.href='/',6000)</script></body></html>");
    _rebootPending = true;
    _rebootAtMs = millis();
  } else {
    _server.send(500, "text/html",
                 "<html><body style='font-family:sans-serif;text-align:center;padding:40px'>"
                 "<h2>Errore OTA</h2><a href='/'>Torna indietro</a></body></html>");
  }
}

void WebPortal::handleNotFound() {
  if (_apMode) {
    _server.sendHeader("Location", "http://192.168.4.1/", true);
    _server.send(302, "text/plain", "");
  } else {
    _server.send(404, "text/plain", "Not Found");
  }
}
