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
<title>Sveglia Mimo</title>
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
.wlist{display:flex;flex-direction:column;gap:6px;margin-top:8px}
.witem{display:flex;justify-content:space-between;align-items:center;gap:8px;background:var(--sub);border:1px solid var(--bd);border-radius:12px;padding:8px 10px}
.witem.clickable{cursor:pointer}
.witem.clickable:active{opacity:.8}
.wname{font-size:13px;font-weight:600;word-break:break-word}
.wmeta{font-size:11px;color:var(--mut);margin-top:2px}
.wbtns{display:flex;gap:6px;flex-shrink:0}
.btn.sm{padding:6px 10px;font-size:12px;border-radius:9px;width:auto}
.btn.del{background:transparent;color:#C83A32;border:1px solid rgba(200,58,50,.35)}
.btn.danger{background:#C83A32;color:#fff}
.pwrow{display:flex;gap:6px;width:100%}
.wbanner{background:var(--sub);border-left:3px solid var(--acc);border-radius:10px;padding:9px 11px;font-size:12px;margin-top:8px;display:none}
.wbanner.show{display:block}
.wtag{display:inline-block;font-size:10px;padding:2px 6px;border-radius:99px;background:var(--card);border:1px solid var(--bd);color:var(--mut);margin-left:6px;vertical-align:middle}
.wtag.ok{color:var(--ok);border-color:var(--ok)}
.aslot{background:var(--sub);border:1px solid var(--bd);border-radius:14px;padding:10px;margin-bottom:8px}
.dayrow{display:flex;gap:4px;flex-wrap:wrap;margin-top:8px}
.dpill{border:1px solid var(--bd);background:var(--card);color:var(--mut);border-radius:99px;padding:4px 8px;font-size:11px;font-weight:700;cursor:pointer}
.dpill.on{background:var(--acc);color:#fff;border-color:var(--acc)}
.dpre{font-size:10px;padding:3px 7px;border-radius:99px;border:1px solid var(--bd);background:transparent;color:var(--mut);cursor:pointer}
.pbar{width:100%;height:10px;background:var(--sub);border-radius:99px;overflow:hidden;border:1px solid var(--bd);margin:8px 0}
.pfill{height:100%;background:var(--acc);width:0%;transition:width .25s}
.otabnr{display:none;align-items:center;justify-content:space-between;gap:8px;background:var(--card);border:1px solid var(--acc);border-left:4px solid var(--acc);border-radius:14px;padding:9px 12px;margin-bottom:12px;box-shadow:0 2px 6px rgba(0,0,0,.05)}
.otabnr.show{display:flex}
.otabnr-txt{font-size:13px;font-weight:600;color:var(--txt)}
.otabnr-x{background:transparent;border:none;color:var(--mut);font-size:18px;line-height:1;padding:2px 6px;cursor:pointer}
</style>
</head>
<body>
<div class="hdr">
  <div class="brand"><span class="dot"></span>Sveglia Mimo</div>
  <div class="pill" id="netBadge">Connessione...</div>
</div>

<div class="otabnr" id="otaUpdBanner">
  <div class="otabnr-txt" id="otaUpdBannerTxt">Nuovo aggiornamento disponibile</div>
  <div class="wbtns" style="align-items:center">
    <button class="btn sm" type="button" onclick="jumpToOtaCard()">Aggiorna</button>
    <button class="otabnr-x" type="button" aria-label="Chiudi" onclick="dismissOtaBanner()">&times;</button>
  </div>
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
  <h2>Sveglia Pro &amp; Pomodoro</h2>
  <div id="alarmSlotsBox"></div>
  <div class="grid2" style="margin-top:8px">
    <div><label class="small">Snooze</label>
      <select id="alrSnz"><option value="0">OFF</option><option value="5">5 min</option><option value="9">9 min</option><option value="10">10 min</option><option value="15">15 min</option></select>
    </div>
    <div><label class="small">Alba anticipata</label>
      <select id="alrSun"><option value="0">OFF (60s allo scatto)</option><option value="5">5 min prima</option><option value="10">10 min prima</option><option value="15">15 min prima</option></select>
    </div>
  </div>
  <button class="btn sec" id="btnStopAlarm" style="display:none;margin-top:8px" onclick="doAction('alarm_stop')">Spegni Sveglia</button>
  <div style="margin-top:12px;padding-top:10px;border-top:1px solid var(--bd)">
    <div class="row"><label>Durata Focus (min)</label><input type="number" id="pomoMin" min="5" max="60" value="25" style="max-width:100px"></div>
    <div class="row"><label>Cicli automatici Focus / Pausa</label><input type="checkbox" id="pomoCyc"></div>
    <div class="grid2">
      <div><label class="small">Pausa breve (1-15m)</label><input type="number" id="pomoBrk" min="1" max="15" value="5"></div>
      <div><label class="small">Pausa lunga (5-45m)</label><input type="number" id="pomoLng" min="5" max="45" value="15"></div>
    </div>
    <div class="row" style="margin-top:8px"><label>Pausa lunga ogni (sessioni)</label><input type="number" id="pomoCnt" min="2" max="8" value="4" style="max-width:100px"></div>
  </div>
</div>

<div class="card">
  <h2>Meteo Open-Meteo</h2>
  <div class="pwrow" style="margin-bottom:8px">
    <input type="text" id="wQuery" maxlength="40" placeholder="Cerca città (es. Milano, Roma)..." onkeydown="if(event.key==='Enter')searchCity()">
    <button class="btn sec sm" type="button" id="btnSearchCity" onclick="searchCity()">Cerca</button>
  </div>
  <div class="wbanner" id="wSearchBanner" style="margin-top:0;margin-bottom:8px"></div>
  <div class="wlist" id="wSearchList" style="margin-top:0;margin-bottom:10px"></div>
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
  <div class="row"><label>Quadrante Home</label>
    <select id="watchface" style="max-width:170px">
      <option value="0">Braun (Classico)</option>
      <option value="1">Flip Clock</option>
      <option value="2">Analogico</option>
    </select>
  </div>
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
  <div class="row"><input type="range" id="manBri" min="20" max="255" value="190" oninput="manBriVal.textContent=this.value"></div>
  <div class="row"><label>Rotazione Display</label>
    <select id="tftRot" style="max-width:140px"><option value="1">Standard (1)</option><option value="3">Capovolto (3)</option></select>
  </div>
</div>

<div class="card" id="calCard">
  <h2>Google Calendar (Sveglia Mimo)</h2>
  <div class="grid2" style="margin-bottom:10px">
    <div class="stat"><div class="k">Stato</div><div class="v" id="calState" style="font-size:15px">--</div><div class="wmeta" id="calCfgInfo">--</div></div>
    <div class="stat"><div class="k">Eventi (48h)</div><div class="v" id="calEvCnt" style="font-size:15px">0</div><div class="wmeta" id="calSyncInfo">--</div></div>
  </div>
  <div class="wbanner" id="calErrBanner"></div>
  <div id="calPairBox" style="display:none;background:var(--sub);border:1px solid var(--bd);border-radius:14px;padding:12px;margin-top:10px">
    <div class="row" style="margin-bottom:8px">
      <div>
        <div class="small" style="margin-top:0;text-transform:uppercase;letter-spacing:.06em">Codice Sveglia Mimo</div>
        <div style="font-size:20px;font-weight:700;color:var(--acc);letter-spacing:.08em" id="calPairCode">---</div>
      </div>
      <div class="pill" id="calPairTtl">--:--</div>
    </div>
    <a class="btn" id="calPairLink" href="#" target="_blank" rel="noopener">Apri pagina collegamento</a>
  </div>
  <div class="grid2" style="margin-top:10px">
    <button class="btn" id="btnCalPair" onclick="startCalPair()">Genera QR / Link</button>
    <button class="btn sec" id="btnCalSync" onclick="refreshCalendar()">Aggiorna ora</button>
  </div>
  <div style="margin-top:12px;padding-top:10px;border-top:1px solid var(--bd)">
    <div class="row"><label>Promemoria 10 min prima (LED + tick)</label><input type="checkbox" id="calRem10m" onchange="saveCalReminder(this.checked)"></div>
  </div>
</div>

<div class="card" id="wifiCard">
  <h2>Rete Wi-Fi</h2>
  <div class="grid2" style="margin-bottom:10px">
    <div class="stat"><div class="k">Stato</div><div class="v" id="wfSsid" style="font-size:15px">--</div><div class="wmeta" id="wfIp">--</div></div>
    <div class="stat"><div class="k">Segnale</div><div class="v" id="wfRssi" style="font-size:15px">--</div><div class="wmeta" id="wfQual">--</div></div>
  </div>
  <div class="wbanner" id="wfBanner"></div>
  <div style="margin-top:10px">
    <button class="btn sec" id="btnScanWifi" onclick="scanWifi()">Cerca reti vicine</button>
    <div class="wlist" id="wfScanList"></div>
  </div>
  <div style="margin-top:12px;padding-top:12px;border-top:1px solid var(--bd)">
    <div class="row"><label>SSID</label><input type="text" id="wifiSsid" maxlength="32" placeholder="Nome rete (anche nascosta)" style="max-width:230px"></div>
    <div class="row"><label>Password</label>
      <div class="pwrow" style="max-width:230px">
        <input type="password" id="wifiPass" maxlength="63" placeholder="Vuota se aperta (8-63 car.)">
        <button class="btn sec sm" type="button" id="btnTogglePw" onclick="togglePw()">Mostra</button>
      </div>
    </div>
    <button class="btn" id="btnSaveWifi" onclick="saveWifi()">Salva e connetti</button>
    <p class="small">Le password salvate non vengono mai mostrate in chiaro.</p>
  </div>
  <div style="margin-top:12px;padding-top:12px;border-top:1px solid var(--bd)">
    <div class="small" style="margin-top:0;margin-bottom:6px;text-transform:uppercase;letter-spacing:.06em">Reti salvate (<span id="wfSavedCnt">0</span>/4)</div>
    <div class="wlist" id="wfSavedList"></div>
  </div>
</div>

<button class="btn" style="margin-bottom:12px" onclick="saveSettings()">Salva Impostazioni</button>

<div class="card">
  <h2>Backup &amp; Ripristino Configurazione</h2>
  <div class="grid2">
    <a class="btn sec" href="/api/backup">Scarica Backup .json</a>
    <button class="btn sec" onclick="$('restoreFile').click()">Ripristina .json</button>
  </div>
  <input type="file" id="restoreFile" accept=".json,application/json" style="display:none" onchange="uploadBackup(this)">
  <p class="small">Salva o ripristina tutte le preferenze NVS e gli SSID salvati (le password Wi-Fi non vengono mai esportate in chiaro).</p>
</div>

<div class="card" id="otaCard">
  <h2>Aggiornamento Firmware (OTA)</h2>
  <div class="row"><label>Versione attuale</label><span class="pill" id="fwVerBadge">v1.0.0</span></div>
  <div style="margin-bottom:10px">
    <button class="btn" id="btnOtaCheck" onclick="checkRemoteOta()">Cerca aggiornamenti</button>
    <div id="otaRemoteBox" style="display:none;background:var(--sub);border:1px solid var(--bd);border-radius:14px;padding:10px;margin-top:8px">
      <div class="wname" id="otaStateTxt">--</div>
      <div class="wmeta" id="otaNotesTxt" style="margin-top:4px"></div>
      <div class="pbar" id="otaBarWrap" style="display:none"><div class="pfill" id="otaBarFill"></div></div>
      <button class="btn" id="btnOtaInstall" style="display:none;margin-top:8px" onclick="installRemoteOta()">Installa ora</button>
    </div>
  </div>
  <div style="margin-top:12px;padding-top:12px;border-top:1px solid var(--bd)">
    <div class="small" style="margin-top:0;margin-bottom:8px;text-transform:uppercase;letter-spacing:.06em">Caricamento manuale (.bin)</div>
    <form method="POST" action="/update" enctype="multipart/form-data" id="otaForm">
      <input type="file" name="update" accept=".bin" required style="margin-bottom:10px;width:100%">
      <button class="btn sec" type="submit">Carica Firmware .bin</button>
    </form>
    <p class="small">Da Arduino IDE: Sketch &rarr; Esporta binario compilato (.bin).</p>
  </div>
</div>

<div class="card" style="border-color:rgba(200,58,50,.35)">
  <h2 style="color:#C83A32">Zona pericolosa</h2>
  <p class="small" style="margin-top:0;margin-bottom:10px">Cancella tutte le reti Wi-Fi, sveglie, impostazioni, statistiche e scollega Google Calendar (Sveglia Mimo). La sveglia si riavvierà in modalità configurazione AP.</p>
  <button class="btn danger" id="btnFactoryReset" onclick="triggerFactoryReset()">Ripristina dati di fabbrica</button>
  <div class="wbanner" id="frBanner" style="border-left-color:#C83A32"></div>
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

let alarmState=[{en:false,h:7,m:30,d:127},{en:false,h:8,m:0,d:62},{en:false,h:9,m:0,d:65}];
const DAY_LBL=['L','M','M','G','V','S','D'],DAY_BIT=[1,2,3,4,5,6,0];
function renderAlarms(){
  const box=$('alarmSlotsBox');box.textContent='';
  alarmState.forEach((a,idx)=>{
    const card=document.createElement('div');card.className='aslot';
    const top=document.createElement('div');top.className='row';top.style.marginBottom='4px';
    const lbl=document.createElement('label');lbl.style.fontWeight='600';lbl.textContent='Sveglia '+(idx+1);
    const right=document.createElement('div');right.style.display='flex';right.style.alignItems='center';right.style.gap='8px';
    const tm=document.createElement('input');tm.type='time';tm.style.width='112px';
    tm.value=String(a.h).padStart(2,'0')+':'+String(a.m).padStart(2,'0');
    tm.onchange=()=>{const [hh,mm]=tm.value.split(':').map(Number);a.h=hh||0;a.m=mm||0;};
    const chk=document.createElement('input');chk.type='checkbox';chk.checked=!!a.en;
    chk.onchange=()=>{a.en=chk.checked;};
    right.appendChild(tm);right.appendChild(chk);
    top.appendChild(lbl);top.appendChild(right);
    card.appendChild(top);
    const dr=document.createElement('div');dr.className='dayrow';
    DAY_LBL.forEach((ch,di)=>{
      const b=document.createElement('button');b.type='button';
      const bit=1<<DAY_BIT[di];
      b.className='dpill'+((a.d&bit)?' on':'');
      b.textContent=ch;
      b.onclick=()=>{a.d^=bit;renderAlarms();};
      dr.appendChild(b);
    });
    [['Tutti',127],['Lun-Ven',62],['1x',0]].forEach(([name,mask])=>{
      const pb=document.createElement('button');pb.type='button';
      pb.className='dpre';pb.textContent=name;
      if(a.d===mask){pb.style.borderColor='var(--acc)';pb.style.color='var(--acc)';}
      pb.onclick=()=>{a.d=mask;renderAlarms();};
      dr.appendChild(pb);
    });
    card.appendChild(dr);
    box.appendChild(card);
  });
}

async function poll(){
  try{
    const r=await fetch('/api/status');
    const d=await r.json();
    document.body.classList.toggle('dark',!!d.cfg.darkMode);
    $('netBadge').textContent=d.apMode?('AP '+d.ip):(d.wifiConnected?d.ip:'Offline');
    $('stTime').textContent=d.time+(d.windDown?' 🌇':(d.nightActive?' 🌙':''));
    if(d.fwVersion)$('fwVerBadge').textContent='v'+d.fwVersion;
    const ob=$('otaUpdBanner');
    if(d.otaAvailable&&!otaBannerDismissed){
      $('otaUpdBannerTxt').textContent='Nuovo aggiornamento disponibile: v'+(d.otaLatest||'');
      ob.classList.add('show');
    }else{
      ob.classList.remove('show');
    }
    const pTag=d.pomoPhase===2?' P.Lunga':(d.pomoPhase===1?' Pausa':(d.pomoRunning?' *':''));
    $('stPomo').textContent=d.pomo+pTag;
    $('stRoom').textContent=d.sensorValid?(d.temp.toFixed(1)+'° / '+Math.round(d.hum)+'%'):'--.-° / --%';
    $('stCity').textContent=d.cfg.weatherCity||'Meteo';
    $('stWeather').textContent=d.weatherValid?(d.weatherTemp.toFixed(1)+'° '+d.weatherDesc):(d.weatherDesc||'--.-°');
    $('stSpeed').textContent=d.stPhase===3?('Speed: '+d.stMbps.toFixed(1)+' Mbps | Ping '+d.stPing+'ms'):('Speedtest: '+d.stMsg);
    const stopBtn=$('btnStopAlarm');
    if(d.alarmRinging){stopBtn.style.display='block';stopBtn.textContent='Spegni Sveglia';}
    else if(d.snoozeActive){stopBtn.style.display='block';stopBtn.textContent='Annulla Snooze ('+(d.snoozeTime||'')+')';}
    else{stopBtn.style.display='none';}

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
      if(Array.isArray(c.alarms)&&c.alarms.length===3){
        alarmState=c.alarms.map(x=>({en:!!x.en,h:x.h||0,m:x.m||0,d:(x.d!==undefined)?x.d:127}));
      }
      renderAlarms();
      $('alrSnz').value=(c.alrSnz!==undefined)?c.alrSnz:9;
      $('alrSun').value=(c.alrSun!==undefined)?c.alrSun:10;
      $('pomoMin').value=c.pomoMin;
      $('pomoCyc').checked=(c.pomoCyc!==undefined)?!!c.pomoCyc:true;
      $('pomoBrk').value=c.pomoBrk||5;
      $('pomoLng').value=c.pomoLng||15;
      $('pomoCnt').value=c.pomoCnt||4;
      $('wCity').value=c.weatherCity;
      $('wLat').value=c.weatherLat;
      $('wLon').value=c.weatherLon;
      $('webhookUrl').value=c.webhookUrl||'';
      $('whPomoStart').checked=!!c.whPomoStart;
      $('whPomoEnd').checked=!!c.whPomoEnd;
      $('whAlarm').checked=!!c.whAlarm;
      $('darkMode').checked=c.darkMode;
      $('watchface').value=(c.watchface!==undefined)?c.watchface:0;
      $('buzzerEn').checked=c.buzzerEn;
      $('buzzerTone').value=c.buzzerTone||0;
      $('scrTimeout').value=(c.scrTimeout!==undefined)?c.scrTimeout:1;
      $('autoBri').checked=c.autoBri;
      $('manBri').value=c.manBri; $('manBriVal').textContent=c.manBri;
      $('tftRot').value=c.tftRot;
      if(c.calRem10m!==undefined)$('calRem10m').checked=!!c.calRem10m;
    }
  }catch(e){}
}

function utf8Len(s){return new TextEncoder().encode(s).length;}
function rssiLabel(r){
  if(r===0||r<-110)return 'N/D';
  if(r>=-55)return 'Ottimo';
  if(r>=-67)return 'Buono';
  if(r>=-78)return 'Discreto';
  return 'Debole';
}
function setWfBanner(txt){
  const b=$('wfBanner');
  if(!txt){b.classList.remove('show');b.textContent='';return;}
  b.textContent=txt;b.classList.add('show');
}
function togglePw(){
  const inp=$('wifiPass'),btn=$('btnTogglePw');
  if(inp.type==='password'){inp.type='text';btn.textContent='Nascondi';}
  else{inp.type='password';btn.textContent='Mostra';}
}

async function pollWifi(){
  try{
    const r=await fetch('/api/wifi/status');
    const w=await r.json();
    $('wfSsid').textContent=w.apMode?'AP: SvegliaMimo-Setup':(w.wifiConnected?(w.ssid||'Connesso'):'Disconnesso');
    $('wfIp').textContent=w.ip||'--';
    $('wfRssi').textContent=(w.wifiConnected&&!w.apMode&&w.rssi<0)?(w.rssi+' dBm'):'--';
    $('wfQual').textContent=(w.wifiConnected&&!w.apMode&&w.rssi<0)?rssiLabel(w.rssi):(w.apMode?'Modalita Setup':'Offline');
    if(w.switching&&w.switchMsg)setWfBanner(w.switchMsg);
    renderSavedWifi(w.saved||[],w.wifiConnected&&!w.apMode?w.ssid:'');
  }catch(e){}
}

function renderSavedWifi(list,connSsid){
  $('wfSavedCnt').textContent=list.length;
  const box=$('wfSavedList');
  box.textContent='';
  if(!list.length){
    const p=document.createElement('p');
    p.className='small';p.textContent='Nessuna rete salvata.';
    box.appendChild(p);return;
  }
  list.forEach(item=>{
    const row=document.createElement('div');row.className='witem';
    const left=document.createElement('div');
    const nm=document.createElement('div');nm.className='wname';nm.textContent=item.ssid;
    const tag=document.createElement('span');
    tag.className='wtag'+(item.ssid===connSsid?' ok':'');
    tag.textContent=item.ssid===connSsid?'Connessa':(item.active?'Preferita':'Salvata');
    nm.appendChild(tag);
    const meta=document.createElement('div');meta.className='wmeta';
    meta.textContent=item.hasPass?'Password salvata':'Rete aperta';
    left.appendChild(nm);left.appendChild(meta);
    const btns=document.createElement('div');btns.className='wbtns';
    if(item.ssid!==connSsid){
      const bc=document.createElement('button');bc.className='btn sec sm';bc.textContent='Connetti';
      bc.onclick=()=>connectSavedWifi(item.ssid);
      btns.appendChild(bc);
    }
    const bd=document.createElement('button');bd.className='btn del sm';bd.textContent='Elimina';
    bd.onclick=()=>deleteSavedWifi(item.ssid,item.ssid===connSsid,list.length);
    btns.appendChild(bd);
    row.appendChild(left);row.appendChild(btns);box.appendChild(row);
  });
}

let scanTimer=null;
async function scanWifi(){
  const btn=$('btnScanWifi');
  btn.disabled=true;btn.textContent='Scansione in corso...';
  if(scanTimer){clearTimeout(scanTimer);scanTimer=null;}
  try{
    const r=await fetch('/api/wifi/scan?start=1');
    const d=await r.json();
    if(!r.ok||!d.ok){
      showToast(d.msg||'Scansione non disponibile');
      btn.disabled=false;btn.textContent='Cerca reti vicine';
      return;
    }
    pollScanResult(0);
  }catch(e){
    showToast('Errore scansione');
    btn.disabled=false;btn.textContent='Cerca reti vicine';
  }
}

async function pollScanResult(attempt){
  const btn=$('btnScanWifi');
  try{
    const r=await fetch('/api/wifi/scan');
    const d=await r.json();
    if(d.scanning&&attempt<18){
      scanTimer=setTimeout(()=>pollScanResult(attempt+1),700);
      return;
    }
    btn.disabled=false;btn.textContent='Cerca reti vicine';
    const box=$('wfScanList');box.textContent='';
    if(!d.nets||!d.nets.length){
      const p=document.createElement('p');p.className='small';p.textContent='Nessuna rete trovata.';
      box.appendChild(p);return;
    }
    d.nets.forEach(n=>{
      const row=document.createElement('div');row.className='witem clickable';
      row.onclick=()=>{
        $('wifiSsid').value=n.ssid;
        $('wifiPass').value='';
        $('wifiPass').focus();
        showToast('SSID selezionato: '+n.ssid);
      };
      const left=document.createElement('div');
      const nm=document.createElement('div');nm.className='wname';nm.textContent=n.ssid;
      const meta=document.createElement('div');meta.className='wmeta';
      meta.textContent=(n.enc?'Protetta':'Aperta')+' · '+rssiLabel(n.rssi);
      left.appendChild(nm);left.appendChild(meta);
      const right=document.createElement('div');right.className='wmeta';right.textContent=n.rssi+' dBm';
      row.appendChild(left);row.appendChild(right);box.appendChild(row);
    });
  }catch(e){
    btn.disabled=false;btn.textContent='Cerca reti vicine';
  }
}

async function saveWifi(){
  const ssid=$('wifiSsid').value;
  const pass=$('wifiPass').value;
  const sl=utf8Len(ssid),pl=utf8Len(pass);
  if(sl<1||sl>32){showToast('SSID obbligatorio (max 32 byte)');return;}
  if(pl>0&&(pl<8||pl>63)){showToast('Password: vuota (aperta) oppure 8-63 byte');return;}
  try{
    const r=await fetch('/api/wifi/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid,pass})});
    const d=await r.json();
    if(r.ok&&d.ok){
      $('wifiPass').value='';
      setWfBanner(d.msg||'Credenziali salvate. Connessione in corso...');
      showToast('Credenziali salvate!');
      setTimeout(pollWifi,2500);
    }else showToast(d.err||'Errore salvataggio Wi-Fi');
  }catch(e){showToast('Errore rete');}
}

async function connectSavedWifi(ssid){
  try{
    const r=await fetch('/api/wifi/connect',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid})});
    const d=await r.json();
    if(r.ok&&d.ok){
      setWfBanner(d.msg||'Connessione alla rete selezionata...');
      showToast('Cambio rete avviato');
      setTimeout(pollWifi,2500);
    }else showToast(d.err||'Errore connessione');
  }catch(e){showToast('Errore rete');}
}

async function deleteSavedWifi(ssid,isConn,total){
  if(isConn||total<=1){
    const msg=total<=1
      ?('Eliminare l\'unica rete salvata ("'+ssid+'")? La sveglia passera in modalita AP SvegliaMimo-Setup.')
      :('Eliminare la rete attualmente connessa ("'+ssid+'")?');
    if(!confirm(msg))return;
  }
  try{
    const r=await fetch('/api/wifi/delete',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid})});
    const d=await r.json();
    if(r.ok&&d.ok){
      showToast('Rete eliminata');
      if(d.switched)setWfBanner('Rete attiva eliminata. Cambio rete / AP in corso...');
      pollWifi();
    }else showToast(d.err||'Errore eliminazione');
  }catch(e){showToast('Errore rete');}
}

function setCityBanner(txt){
  const b=$('wSearchBanner');
  if(!txt){b.classList.remove('show');b.textContent='';return;}
  b.textContent=txt;b.classList.add('show');
}

async function searchCity(){
  const q=$('wQuery').value.trim();
  const box=$('wSearchList'),btn=$('btnSearchCity');
  box.textContent='';
  setCityBanner('');
  if(q.length<2){showToast('Inserisci almeno 2 caratteri');return;}
  btn.disabled=true;btn.textContent='Cerco...';
  const ac=typeof AbortController!=='undefined'?new AbortController():null;
  const tm=ac?setTimeout(()=>ac.abort(),6000):null;
  try{
    const url='https://geocoding-api.open-meteo.com/v1/search?name='+encodeURIComponent(q)+'&count=5&language=it&format=json';
    const r=await fetch(url,ac?{signal:ac.signal}:undefined);
    if(!r.ok)throw new Error('http');
    const d=await r.json();
    const res=d&&Array.isArray(d.results)?d.results:[];
    if(!res.length){
      setCityBanner('Nessuna città trovata.');
      return;
    }
    res.forEach(item=>{
      const row=document.createElement('div');row.className='witem clickable';
      const parts=[item.name,item.admin1,item.country_code].filter(Boolean);
      const label=parts.join(', ');
      row.onclick=()=>{
        $('wCity').value=String(item.name||'').slice(0,23);
        $('wLat').value=Number(item.latitude).toFixed(4);
        $('wLon').value=Number(item.longitude).toFixed(4);
        box.textContent='';
        setCityBanner('');
        showToast('Selezionata: '+item.name+' (premi Salva Impostazioni)');
      };
      const left=document.createElement('div');
      const nm=document.createElement('div');nm.className='wname';nm.textContent=label;
      const meta=document.createElement('div');meta.className='wmeta';
      meta.textContent=Number(item.latitude).toFixed(4)+', '+Number(item.longitude).toFixed(4);
      left.appendChild(nm);left.appendChild(meta);
      row.appendChild(left);box.appendChild(row);
    });
  }catch(e){
    setCityBanner('Richiede connessione Internet (non disponibile in modalità AP offline).');
  }finally{
    if(tm)clearTimeout(tm);
    btn.disabled=false;btn.textContent='Cerca';
  }
}

async function saveSettings(){
  const [r,g,b]=hexToRgb($('ledColor').value);
  const body={
    ledPreset:Number($('ledPreset').value),
    ledR:r,ledG:g,ledB:b,
    ledBri:Number($('ledBri').value),
    nightEn:$('nightEn').checked,
    windDownEn:$('windDownEn').checked,
    nightStart:Number($('nightStart').value),
    nightEnd:Number($('nightEnd').value),
    alarms:alarmState.map(x=>({en:!!x.en,h:x.h|0,m:x.m|0,d:x.d&127})),
    alrSnz:Number($('alrSnz').value),
    alrSun:Number($('alrSun').value),
    pomoMin:Number($('pomoMin').value),
    pomoCyc:$('pomoCyc').checked,
    pomoBrk:Number($('pomoBrk').value),
    pomoLng:Number($('pomoLng').value),
    pomoCnt:Number($('pomoCnt').value),
    weatherCity:$('wCity').value,
    weatherLat:Number($('wLat').value),
    weatherLon:Number($('wLon').value),
    webhookUrl:$('webhookUrl').value.trim(),
    whPomoStart:$('whPomoStart').checked,
    whPomoEnd:$('whPomoEnd').checked,
    whAlarm:$('whAlarm').checked,
    darkMode:$('darkMode').checked,
    watchface:Number($('watchface').value),
    buzzerEn:$('buzzerEn').checked,
    buzzerTone:Number($('buzzerTone').value),
    scrTimeout:Number($('scrTimeout').value),
    autoBri:$('autoBri').checked,
    manBri:Number($('manBri').value),
    tftRot:Number($('tftRot').value),
    calRem10m:$('calRem10m').checked
  };
  try{
    const res=await fetch('/api/settings',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
    if(res.ok){
      showToast('Impostazioni salvate!');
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

let calPairPollTimer=null;
async function pollCalendar(){
  try{
    const r=await fetch('/api/calendar/status');
    const c=await r.json();
    $('calCfgInfo').textContent=c.configured?('Configurato ('+c.deviceId+')'):'Secret mancante';
    if(!c.configured){
      $('calState').textContent='Non attivo';
    }else{
      $('calState').textContent=c.paired?'Collegato':'Non collegato';
    }
    $('calEvCnt').textContent=c.paired?String(c.activeEvents):'--';
    $('calSyncInfo').textContent=c.loading?'Aggiornamento...':(c.lastSync?('Sync '+c.lastSync):'In attesa');
    const eb=$('calErrBanner');
    if(c.lastError){
      eb.textContent='Stato sync: '+c.lastError;
      eb.classList.add('show');
    }else if(c.pairError){
      eb.textContent='Errore pairing: '+c.pairError;
      eb.classList.add('show');
    }else if(c.pairExpired&&!c.pairActive&&!c.pairLoading){
      eb.textContent='Codice QR scaduto. Premi Genera QR / Link per crearne uno nuovo.';
      eb.classList.add('show');
    }else{
      eb.textContent='';
      eb.classList.remove('show');
    }
    if(document.activeElement!==$('calRem10m')){
      $('calRem10m').checked=!!c.reminder10m;
    }
    const pbox=$('calPairBox');
    if(c.pairActive&&c.pairUrl){
      pbox.style.display='block';
      $('calPairCode').textContent=c.displayCode||'---';
      const mm=String(Math.floor((c.pairTtlLeft||0)/60)).padStart(2,'0');
      const ss=String((c.pairTtlLeft||0)%60).padStart(2,'0');
      $('calPairTtl').textContent='Scade '+mm+':'+ss;
      $('calPairLink').href=c.pairUrl;
      $('calPairLink').textContent=c.paired?'Apri pagina gestione / scollega':'Apri pagina collegamento';
    }else{
      pbox.style.display='none';
    }
    $('btnCalPair').disabled=!c.configured||!!c.pairLoading;
    $('btnCalSync').disabled=!c.configured||!!c.loading;
  }catch(e){}
}

async function startCalPair(){
  const btn=$('btnCalPair');
  btn.disabled=true;btn.textContent='Richiesta...';
  if(calPairPollTimer){clearTimeout(calPairPollTimer);calPairPollTimer=null;}
  try{
    const r=await fetch('/api/calendar/pair',{method:'POST',headers:{'Content-Type':'application/json'},body:'{}'});
    const d=await r.json();
    if(!r.ok||!d.ok){
      showToast(d.err||'Impossibile avviare pairing');
      btn.disabled=false;btn.textContent='Genera QR / Link';
      return;
    }
    waitCalPairReady(0);
  }catch(e){
    showToast('Errore rete');
    btn.disabled=false;btn.textContent='Genera QR / Link';
  }
}

async function waitCalPairReady(step){
  const btn=$('btnCalPair');
  try{
    const r=await fetch('/api/calendar/status');
    const c=await r.json();
    if(c.pairLoading&&step<18){
      calPairPollTimer=setTimeout(()=>waitCalPairReady(step+1),700);
      return;
    }
    btn.disabled=false;btn.textContent='Genera QR / Link';
    await pollCalendar();
    if(c.pairActive&&c.pairUrl){
      showToast('Codice Mimo pronto: '+c.displayCode);
    }else if(c.pairError){
      showToast('Errore pairing: '+c.pairError);
    }
  }catch(e){
    btn.disabled=false;btn.textContent='Genera QR / Link';
  }
}

async function refreshCalendar(){
  try{
    const r=await fetch('/api/calendar/refresh',{method:'POST',headers:{'Content-Type':'application/json'},body:'{}'});
    const d=await r.json();
    if(r.ok&&d.ok){
      showToast('Aggiornamento Calendar avviato');
      setTimeout(pollCalendar,1200);
      setTimeout(pollCalendar,4000);
    }else showToast(d.err||'Sync non disponibile');
  }catch(e){showToast('Errore rete');}
}

async function saveCalReminder(en){
  try{
    const r=await fetch('/api/calendar/reminder',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({enabled:!!en})});
    if(r.ok)showToast(en?'Promemoria 10 min attivo':'Promemoria 10 min disattivato');
  }catch(e){}
}

let otaPollTimer=null;
let otaBannerDismissed=false;
function dismissOtaBanner(){
  otaBannerDismissed=true;
  $('otaUpdBanner').classList.remove('show');
}
function jumpToOtaCard(){
  const card=$('otaCard');
  if(card){
    card.scrollIntoView({behavior:'smooth',block:'center'});
    card.style.borderColor='var(--acc)';
    setTimeout(()=>{card.style.borderColor='';},2200);
  }
  pollOtaStatus();
}
function renderOtaUi(o){
  if(o.currentVersion)$('fwVerBadge').textContent='v'+o.currentVersion;
  const box=$('otaRemoteBox'),stTxt=$('otaStateTxt'),notes=$('otaNotesTxt');
  const barW=$('otaBarWrap'),barF=$('otaBarFill'),btnI=$('btnOtaInstall'),btnC=$('btnOtaCheck');
  if(!o.state||o.state==='idle'){box.style.display='none';btnC.disabled=false;return;}
  box.style.display='block';
  barW.style.display='none';
  btnI.style.display='none';
  btnC.disabled=(o.state==='checking'||o.state==='downloading'||o.state==='success');
  if(o.state==='checking'){
    stTxt.textContent='Controllo aggiornamenti in corso...';
    notes.textContent='';
  }else if(o.state==='up_to_date'){
    stTxt.textContent='Firmware aggiornato (v'+(o.currentVersion||'')+')';
    notes.textContent='Nessuna nuova versione disponibile.';
  }else if(o.state==='available'){
    stTxt.textContent='Nuova versione disponibile: v'+(o.latestVersion||'');
    notes.textContent=o.notes||'Pronto per l\'installazione.';
    btnI.style.display='block';
    btnI.disabled=false;
    btnI.textContent='Installa ora (v'+(o.latestVersion||'')+')';
  }else if(o.state==='downloading'){
    stTxt.textContent='Download e flash in corso... '+(o.progress||0)+'%';
    notes.textContent='Non scollegare l\'alimentazione.';
    barW.style.display='block';
    barF.style.width=(o.progress||0)+'%';
  }else if(o.state==='success'){
    stTxt.textContent='Aggiornamento completato! Riavvio...';
    notes.textContent='La pagina si aggiornera al riavvio.';
    barW.style.display='block';
    barF.style.width='100%';
  }else{
    stTxt.textContent='Errore OTA: '+(o.error||'Errore sconosciuto');
    notes.textContent='Il firmware attuale rimane intatto.';
  }
}

async function pollOtaStatus(){
  if(otaPollTimer){clearTimeout(otaPollTimer);otaPollTimer=null;}
  try{
    const r=await fetch('/api/ota/status');
    const o=await r.json();
    renderOtaUi(o);
    if(o.state==='checking'||o.state==='downloading'){
      otaPollTimer=setTimeout(pollOtaStatus,800);
    }else if(o.state==='success'){
      setTimeout(()=>location.reload(),7000);
    }
  }catch(e){
    otaPollTimer=setTimeout(pollOtaStatus,2000);
  }
}

async function checkRemoteOta(){
  $('btnOtaCheck').disabled=true;
  try{
    const r=await fetch('/api/ota/check',{method:'POST',headers:{'Content-Type':'application/json'},body:'{}'});
    const d=await r.json();
    if(r.ok&&d.ok){
      showToast('Controllo aggiornamenti avviato');
      pollOtaStatus();
    }else{
      showToast(d.err||'Controllo non disponibile');
      $('btnOtaCheck').disabled=false;
      pollOtaStatus();
    }
  }catch(e){showToast('Errore rete');$('btnOtaCheck').disabled=false;}
}

async function installRemoteOta(){
  if(!confirm('Installare ora il nuovo firmware remoto? La sveglia spegnera i LED, scrivera la Flash e si riavviera al termine.'))return;
  $('btnOtaInstall').disabled=true;
  try{
    const r=await fetch('/api/ota/install',{method:'POST',headers:{'Content-Type':'application/json'},body:'{}'});
    const d=await r.json();
    if(r.ok&&d.ok){
      showToast('Installazione OTA avviata');
      pollOtaStatus();
    }else{
      showToast(d.err||'Impossibile avviare installazione');
      $('btnOtaInstall').disabled=false;
    }
  }catch(e){showToast('Errore rete');$('btnOtaInstall').disabled=false;}
}

let frArmed=false,frArmTimer=null;
async function triggerFactoryReset(){
  const btn=$('btnFactoryReset'),bn=$('frBanner');
  if(!frArmed){
    frArmed=true;
    btn.textContent='Conferma: clicca di nuovo per resettare';
    if(frArmTimer)clearTimeout(frArmTimer);
    frArmTimer=setTimeout(()=>{
      frArmed=false;
      btn.textContent='Ripristina dati di fabbrica';
    },8000);
    return;
  }
  if(frArmTimer){clearTimeout(frArmTimer);frArmTimer=null;}
  frArmed=false;
  btn.textContent='Ripristina dati di fabbrica';
  if(!confirm('ATTENZIONE: vuoi davvero cancellare reti Wi-Fi, sveglie, impostazioni e scollegare Google Calendar?'))return;
  btn.disabled=true;btn.textContent='Reset in corso...';
  try{
    const r=await fetch('/api/system/factory-reset',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({confirm:true})});
    const d=await r.json();
    if(r.ok&&d.ok){
      bn.textContent=d.msg||'Reset avviato. La sveglia si riavviera in modalita configurazione.';
      bn.classList.add('show');
      showToast('Reset di fabbrica avviato');
    }else{
      showToast(d.err||'Errore avvio reset');
      btn.disabled=false;btn.textContent='Ripristina dati di fabbrica';
    }
  }catch(e){
    showToast('Errore rete');
    btn.disabled=false;btn.textContent='Ripristina dati di fabbrica';
  }
}

poll();
pollWifi();
pollCalendar();
pollStats();
setInterval(poll,3000);
setInterval(pollWifi,5000);
setInterval(pollCalendar,5000);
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
      _otaError(false),
      _scanPending(false),
      _scanStartMs(0) {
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
  _server.on("/api/wifi/status", HTTP_GET, [this]() { handleApiWifiStatus(); });
  _server.on("/api/wifi/scan", HTTP_GET, [this]() { handleApiWifiScan(); });
  _server.on("/api/wifi/save", HTTP_POST, [this]() { handleApiWifiSave(); });
  _server.on("/api/wifi/connect", HTTP_POST, [this]() { handleApiWifiConnect(); });
  _server.on("/api/wifi/delete", HTTP_POST, [this]() { handleApiWifiDelete(); });
  _server.on("/api/calendar/status", HTTP_GET, [this]() { handleApiCalendarStatus(); });
  _server.on("/api/calendar/pair", HTTP_POST, [this]() { handleApiCalendarPair(); });
  _server.on("/api/calendar/refresh", HTTP_POST, [this]() { handleApiCalendarRefresh(); });
  _server.on("/api/calendar/reminder", HTTP_POST, [this]() { handleApiCalendarReminder(); });
  _server.on("/api/system/factory-reset", HTTP_POST, [this]() { handleApiFactoryReset(); });
  _server.on("/api/ota/status", HTTP_GET, [this]() { handleApiOtaStatus(); });
  _server.on("/api/ota/check", HTTP_POST, [this]() { handleApiOtaCheck(); });
  _server.on("/api/ota/install", HTTP_POST, [this]() { handleApiOtaInstall(); });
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
  if (MDNS.begin("svegliamimo")) {
    MDNS.addService("http", "tcp", 80);
  }
  registerRoutes();
}

void WebPortal::startCaptivePortal() {
  _apMode = true;
  // WIFI_AP_STA consente la scansione asincrona reti anche in modalita AP senza far cadere il client
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("SvegliaMimo-Setup");
  _dns.start(53, "*", WiFi.softAPIP());
  registerRoutes();
}

void WebPortal::stopCaptivePortal() {
  if (_apMode) {
    _dns.stop();
    WiFi.softAPdisconnect(true);
    _apMode = false;
  }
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
  doc["fwVersion"]     = FW_VERSION;
  doc["otaAvailable"]  = _live.otaUpdateAvailable;
  doc["otaLatest"]     = _live.otaUpdateAvailable ? _live.ota.latestVersion : "";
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

  char pomoBuf[12];
  const unsigned pSec = (_live.pomoSecondsLeft > 0) ? (unsigned)_live.pomoSecondsLeft : 0U;
  snprintf(pomoBuf, sizeof(pomoBuf), "%02u:%02u", (pSec / 60U) % 100U, pSec % 60U);
  doc["pomo"]         = pomoBuf;
  doc["pomoRunning"]  = _live.pomoRunning;
  doc["pomoPhase"]    = _live.pomoPhase;
  doc["pomoCycle"]    = _live.pomoCycleIdx;
  doc["alarmRinging"] = _live.alarmRinging;
  doc["snoozeActive"] = _live.snoozeActive;
  char snzBuf[8];
  if (_live.snoozeActive) {
    snprintf(snzBuf, sizeof(snzBuf), "%02u:%02u", _live.snoozeHour, _live.snoozeMinute);
  } else {
    snzBuf[0] = '\0';
  }
  doc["snoozeTime"]   = snzBuf;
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
  c["watchface"]   = _cfg->watchface;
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
  c["pomoCyc"]     = _cfg->pomoCycles;
  c["pomoBrk"]     = _cfg->pomoShortBreak;
  c["pomoLng"]     = _cfg->pomoLongBreak;
  c["pomoCnt"]     = _cfg->pomoLongEvery;
  c["alrSnz"]      = _cfg->alarmSnoozeMin;
  c["alrSun"]      = _cfg->alarmSunriseMin;
  JsonArray alrArr = c["alarms"].to<JsonArray>();
  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    JsonObject a = alrArr.add<JsonObject>();
    a["en"] = _cfg->alarms[i].enabled;
    a["h"]  = _cfg->alarms[i].hour;
    a["m"]  = _cfg->alarms[i].minute;
    a["d"]  = _cfg->alarms[i].daysMask;
  }
  c["alarmEn"]     = _cfg->alarms[0].enabled;
  c["alarmH"]      = _cfg->alarms[0].hour;
  c["alarmM"]      = _cfg->alarms[0].minute;
  c["weatherLat"]  = _cfg->weatherLat;
  c["weatherLon"]  = _cfg->weatherLon;
  c["weatherCity"] = _cfg->weatherCity;
  c["webhookUrl"]  = _cfg->webhookUrl;
  c["whPomoStart"] = _cfg->whPomoStart;
  c["whPomoEnd"]   = _cfg->whPomoEnd;
  c["whAlarm"]     = _cfg->whAlarmStart;
  c["calRem10m"]   = _cfg->calReminder10m;
  c["wifiSsid"]    = _cfg->wifiSsid;

  static char out[2048];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiWifiStatus() {
  if (!_cfg) {
    _server.send(500, "application/json", "{\"err\":\"no_cfg\"}");
    return;
  }

  JsonDocument doc;
  doc["apMode"]           = _live.apMode;
  doc["wifiConnected"]    = _live.wifiConnected;
  doc["ssid"]             = _live.connectedSsid;
  doc["ip"]               = _live.ipStr;
  doc["rssi"]             = _live.wifiRssi;
  doc["switching"]        = _live.wifiSwitching;
  doc["switchMsg"]        = _live.wifiSwitchMsg;
  doc["speedtestRunning"] = _live.speedtestRunning;
  doc["maxNets"]          = WIFI_MAX_NETWORKS;

  JsonArray arr = doc["saved"].to<JsonArray>();
  const uint8_t cnt = (_cfg->wifiNetCount <= WIFI_MAX_NETWORKS) ? _cfg->wifiNetCount : WIFI_MAX_NETWORKS;
  for (uint8_t i = 0; i < cnt; ++i) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"]    = _cfg->wifiNets[i].ssid;
    o["hasPass"] = (_cfg->wifiNets[i].pass[0] != '\0');
    o["active"]  = (i == _cfg->wifiActiveIdx);
  }

  static char out[768];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiWifiScan() {
  if (_live.speedtestRunning || _live.wifiSwitching || _live.otaBusy) {
    _server.send(409, "application/json",
                 "{\"ok\":false,\"scanning\":false,\"msg\":\"Occupato (Speedtest, OTA o cambio rete attivo)\"}");
    return;
  }

  const bool forceStart = (_server.hasArg("start") && _server.arg("start") == "1");
  int16_t n = WiFi.scanComplete();

  if (forceStart && n != WIFI_SCAN_RUNNING) {
    WiFi.scanDelete();
    if (WiFi.getMode() == WIFI_AP) {
      WiFi.mode(WIFI_AP_STA);
    }
    const int16_t rc = WiFi.scanNetworks(true, false);
    if (rc == WIFI_SCAN_RUNNING || rc >= 0) {
      _scanPending = true;
      _scanStartMs = millis();
      _server.send(200, "application/json", "{\"ok\":true,\"scanning\":true,\"nets\":[]}");
      return;
    }
    _scanPending = false;
    _server.send(500, "application/json",
                 "{\"ok\":false,\"scanning\":false,\"msg\":\"Impossibile avviare scansione\"}");
    return;
  }

  if (n == WIFI_SCAN_RUNNING) {
    if (_scanPending && (millis() - _scanStartMs > 12000UL)) {
      WiFi.scanDelete();
      _scanPending = false;
      _server.send(200, "application/json",
                   "{\"ok\":false,\"scanning\":false,\"msg\":\"Timeout scansione\",\"nets\":[]}");
      return;
    }
    _server.send(200, "application/json", "{\"ok\":true,\"scanning\":true,\"nets\":[]}");
    return;
  }

  if (n == WIFI_SCAN_FAILED) {
    if (!_scanPending) {
      if (WiFi.getMode() == WIFI_AP) {
        WiFi.mode(WIFI_AP_STA);
      }
      WiFi.scanNetworks(true, false);
      _scanPending = true;
      _scanStartMs = millis();
      _server.send(200, "application/json", "{\"ok\":true,\"scanning\":true,\"nets\":[]}");
      return;
    }
    _scanPending = false;
    _server.send(200, "application/json",
                 "{\"ok\":false,\"scanning\":false,\"msg\":\"Scansione fallita\",\"nets\":[]}");
    return;
  }

  // Risultati pronti (n >= 0): deduplica SSID tenendo il segnale RSSI migliore, max 12
  _scanPending = false;
  struct ScanItem {
    char ssid[33];
    int32_t rssi;
    bool enc;
  };
  static ScanItem items[12];
  uint8_t count = 0;

  for (int16_t i = 0; i < n; ++i) {
    const String s = WiFi.SSID(i);
    if (s.length() == 0 || s.length() > 32) continue;
    const int32_t rssi = WiFi.RSSI(i);
    const bool enc = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);

    int existing = -1;
    for (uint8_t j = 0; j < count; ++j) {
      if (strcmp(items[j].ssid, s.c_str()) == 0) {
        existing = (int)j;
        break;
      }
    }
    if (existing >= 0) {
      if (rssi > items[existing].rssi) {
        items[existing].rssi = rssi;
        items[existing].enc = enc;
      }
    } else if (count < 12U) {
      strncpy(items[count].ssid, s.c_str(), sizeof(items[count].ssid) - 1);
      items[count].ssid[sizeof(items[count].ssid) - 1] = '\0';
      items[count].rssi = rssi;
      items[count].enc = enc;
      count++;
    } else {
      // Sostituisce il peggiore se il nuovo ha RSSI migliore
      uint8_t worstIdx = 0;
      for (uint8_t j = 1; j < count; ++j) {
        if (items[j].rssi < items[worstIdx].rssi) worstIdx = j;
      }
      if (rssi > items[worstIdx].rssi) {
        strncpy(items[worstIdx].ssid, s.c_str(), sizeof(items[worstIdx].ssid) - 1);
        items[worstIdx].ssid[sizeof(items[worstIdx].ssid) - 1] = '\0';
        items[worstIdx].rssi = rssi;
        items[worstIdx].enc = enc;
      }
    }
  }
  WiFi.scanDelete();

  // Ordina per RSSI decrescente
  for (uint8_t i = 0; i < count; ++i) {
    for (uint8_t j = (uint8_t)(i + 1U); j < count; ++j) {
      if (items[j].rssi > items[i].rssi) {
        const ScanItem tmp = items[i];
        items[i] = items[j];
        items[j] = tmp;
      }
    }
  }

  JsonDocument doc;
  doc["ok"] = true;
  doc["scanning"] = false;
  JsonArray nets = doc["nets"].to<JsonArray>();
  for (uint8_t i = 0; i < count; ++i) {
    JsonObject o = nets.add<JsonObject>();
    o["ssid"] = items[i].ssid;
    o["rssi"] = items[i].rssi;
    o["enc"]  = items[i].enc;
  }

  static char out[1536];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiWifiSave() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false,\"err\":\"Config non pronta\"}");
    return;
  }
  if (_live.speedtestRunning) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"Attendi la fine dello Speedtest\"}");
    return;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, _server.arg("plain"));
  if (err) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"Payload JSON non valido\"}");
    return;
  }

  const char* ssid = doc["ssid"].is<const char*>() ? doc["ssid"].as<const char*>() : "";
  const char* pass = doc["pass"].is<const char*>() ? doc["pass"].as<const char*>() : "";

  if (!ConfigManager::isValidWifiSsid(ssid)) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"SSID non valido (1-32 byte)\"}");
    return;
  }
  if (!ConfigManager::isValidWifiPass(pass)) {
    _server.send(400, "application/json",
                 "{\"ok\":false,\"err\":\"Password: vuota per rete aperta oppure 8-63 byte\"}");
    return;
  }

  if (!ConfigManager::upsertWifiNetwork(*_cfg, ssid, pass, false)) {
    _server.send(500, "application/json", "{\"ok\":false,\"err\":\"Salvataggio fallito\"}");
    return;
  }
  _cfgMgr->save(*_cfg);

  // Rispondi subito prima di avviare il cambio rete differito nel loop()
  _flags.wifiChanged = true;
  _flags.wifiSwitchRequested = true;
  _server.send(200, "application/json",
               "{\"ok\":true,\"msg\":\"Credenziali salvate. Connessione alla nuova rete in corso... "
               "Verifica l'eventuale nuovo IP sul display.\"}");
}

void WebPortal::handleApiWifiConnect() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false,\"err\":\"Config non pronta\"}");
    return;
  }
  if (_live.speedtestRunning) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"Attendi la fine dello Speedtest\"}");
    return;
  }

  JsonDocument doc;
  if (deserializeJson(doc, _server.arg("plain"))) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"Payload JSON non valido\"}");
    return;
  }
  const char* ssid = doc["ssid"].is<const char*>() ? doc["ssid"].as<const char*>() : "";
  if (!ConfigManager::selectWifiNetwork(*_cfg, ssid)) {
    _server.send(404, "application/json", "{\"ok\":false,\"err\":\"Rete non trovata\"}");
    return;
  }
  _cfgMgr->save(*_cfg);

  _flags.wifiChanged = true;
  _flags.wifiSwitchRequested = true;
  _server.send(200, "application/json",
               "{\"ok\":true,\"msg\":\"Connessione alla rete selezionata in corso... "
               "Verifica l'eventuale nuovo IP sul display.\"}");
}

void WebPortal::handleApiWifiDelete() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false,\"err\":\"Config non pronta\"}");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, _server.arg("plain"))) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"Payload JSON non valido\"}");
    return;
  }
  const char* ssid = doc["ssid"].is<const char*>() ? doc["ssid"].as<const char*>() : "";
  const bool wasConnected = (_live.wifiConnected && !_live.apMode && strcmp(_live.connectedSsid, ssid) == 0);
  if (!ConfigManager::deleteWifiNetwork(*_cfg, ssid)) {
    _server.send(404, "application/json", "{\"ok\":false,\"err\":\"Rete non trovata\"}");
    return;
  }
  _cfgMgr->save(*_cfg);

  const bool needSwitch = wasConnected || (_cfg->wifiNetCount == 0 && !_live.apMode);
  if (needSwitch) {
    _flags.wifiChanged = true;
    _flags.wifiSwitchRequested = true;
  }

  char resp[96];
  snprintf(resp, sizeof(resp), "{\"ok\":true,\"switched\":%s}", needSwitch ? "true" : "false");
  _server.send(200, "application/json", resp);
}

void WebPortal::handleApiCalendarStatus() {
  if (!_cfg) {
    _server.send(500, "application/json", "{\"err\":\"no_cfg\"}");
    return;
  }

  const CalendarData& cal = _live.calendar;
  const uint32_t refEpoch = (_live.currentEpoch > 1700000000U)
                                ? _live.currentEpoch
                                : cal.serverTime;
  const uint8_t activeEv = CalendarService::getVisibleEvents(cal, refEpoch, nullptr, 0);

  JsonDocument doc;
  doc["configured"]   = cal.configured;
  doc["deviceId"]     = CalendarService::deviceId();
  doc["paired"]       = cal.paired;
  doc["loading"]      = cal.loading;
  doc["activeEvents"] = activeEv;

  char syncBuf[12];
  if (cal.hasSyncTime) {
    snprintf(syncBuf, sizeof(syncBuf), "%02u:%02u",
             (unsigned)(cal.lastSyncHour % 24U),
             (unsigned)(cal.lastSyncMin % 60U));
  } else {
    syncBuf[0] = '\0';
  }
  doc["lastSync"]    = syncBuf;
  doc["lastError"]   = cal.lastError;
  doc["reminder10m"] = _cfg->calReminder10m;

  doc["pairLoading"] = cal.pair.loading;
  doc["pairActive"]  = cal.pair.active;
  doc["pairExpired"] = cal.pair.expired;
  doc["displayCode"] = cal.pair.active ? cal.pair.displayCode : "";
  doc["pairUrl"]     = cal.pair.active ? cal.pair.url : "";
  doc["pairTtlLeft"] = cal.pair.active ? cal.pair.remainSec : 0;
  doc["pairError"]   = cal.pair.error;

  static char out[768];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiCalendarPair() {
  if (!CalendarService::isConfigured()) {
    _server.send(400, "application/json",
                 "{\"ok\":false,\"err\":\"Configura prima cloud_secrets.h\"}");
    return;
  }
  if (!_live.wifiConnected || _live.apMode) {
    _server.send(409, "application/json",
                 "{\"ok\":false,\"err\":\"Connetti prima la sveglia al Wi-Fi\"}");
    return;
  }
  if (_live.speedtestRunning || _live.wifiSwitching) {
    _server.send(409, "application/json",
                 "{\"ok\":false,\"err\":\"Rete occupata, riprova tra pochi secondi\"}");
    return;
  }

  _flags.calendarPairRequested = true;
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleApiCalendarRefresh() {
  if (!CalendarService::isConfigured()) {
    _server.send(400, "application/json",
                 "{\"ok\":false,\"err\":\"Configura prima cloud_secrets.h\"}");
    return;
  }
  if (!_live.wifiConnected || _live.apMode) {
    _server.send(409, "application/json",
                 "{\"ok\":false,\"err\":\"Wi-Fi non connesso\"}");
    return;
  }
  if (_live.speedtestRunning || _live.wifiSwitching) {
    _server.send(409, "application/json",
                 "{\"ok\":false,\"err\":\"Rete occupata, riprova tra pochi secondi\"}");
    return;
  }

  _flags.calendarRefreshRequested = true;
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleApiCalendarReminder() {
  if (!_cfg || !_cfgMgr) {
    _server.send(500, "application/json", "{\"ok\":false}");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, _server.arg("plain"))) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"bad_json\"}");
    return;
  }
  if (doc["enabled"].is<bool>()) {
    _cfg->calReminder10m = doc["enabled"].as<bool>();
    _cfgMgr->save(*_cfg);
    _flags.settingsChanged = true;
  }
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleApiFactoryReset() {
  JsonDocument doc;
  if (deserializeJson(doc, _server.arg("plain"))) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"Payload JSON non valido\"}");
    return;
  }
  if (!doc["confirm"].is<bool>() || !doc["confirm"].as<bool>()) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"Conferma obbligatoria (confirm:true)\"}");
    return;
  }

  // Non blocca l'handler HTTP: il loop() eseguira performFactoryReset() dopo ~600 ms
  _flags.factoryResetRequested = true;
  _server.send(200, "application/json",
               "{\"ok\":true,\"msg\":\"Reset avviato. La sveglia si riavviera in modalita configurazione.\"}");
}

void WebPortal::handleApiOtaStatus() {
  const OtaData& o = _live.ota;
  JsonDocument doc;
  doc["configured"]     = o.configured;
  doc["currentVersion"] = FW_VERSION;
  doc["state"]          = OtaService::stateName(o.state);
  doc["stateCode"]      = (uint8_t)o.state;
  doc["progress"]       = o.progress;
  doc["latestVersion"]  = o.latestVersion;
  doc["notes"]          = o.releaseNotes;
  doc["error"]          = o.lastError;

  static char out[640];
  serializeJson(doc, out, sizeof(out));
  _server.send(200, "application/json", out);
}

void WebPortal::handleApiOtaCheck() {
  if (!OtaService::isConfigured()) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"NO_CLOUD\"}");
    return;
  }
  if (!_live.wifiConnected || _live.apMode) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"OFFLINE\"}");
    return;
  }
  if (_live.speedtestRunning || _live.wifiSwitching || _live.otaBusy) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"BUSY\"}");
    return;
  }
  _flags.otaCheckRequested = true;
  _server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleApiOtaInstall() {
  if (!OtaService::isConfigured()) {
    _server.send(400, "application/json", "{\"ok\":false,\"err\":\"NO_CLOUD\"}");
    return;
  }
  if (!_live.wifiConnected || _live.apMode) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"OFFLINE\"}");
    return;
  }
  if (_live.speedtestRunning || _live.wifiSwitching || _live.otaBusy) {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"BUSY\"}");
    return;
  }
  if (_live.ota.state != OTA_AVAILABLE || _live.ota.downloadUrl[0] == '\0') {
    _server.send(409, "application/json", "{\"ok\":false,\"err\":\"Nessun aggiornamento pronto\"}");
    return;
  }
  _flags.otaInstallRequested = true;
  _server.send(200, "application/json", "{\"ok\":true}");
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
  if (doc["watchface"].is<int>()) {
    const int wf = doc["watchface"].as<int>();
    if (wf >= 0 && wf < WF_COUNT) _cfg->watchface = (uint8_t)wf;
  }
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
  if (doc["pomoCyc"].is<bool>()) {
    const bool pc = doc["pomoCyc"].as<bool>();
    if (pc != _cfg->pomoCycles && !pc) {
      _flags.pomoResetRequested = true;
    }
    _cfg->pomoCycles = pc;
  }
  if (doc["pomoBrk"].is<int>()) _cfg->pomoShortBreak = (uint8_t)constrain(doc["pomoBrk"].as<int>(), 1, 15);
  if (doc["pomoLng"].is<int>()) _cfg->pomoLongBreak  = (uint8_t)constrain(doc["pomoLng"].as<int>(), 5, 45);
  if (doc["pomoCnt"].is<int>()) _cfg->pomoLongEvery  = (uint8_t)constrain(doc["pomoCnt"].as<int>(), 2, 8);

  if (doc["alrSnz"].is<int>()) _cfg->alarmSnoozeMin  = ConfigManager::sanitizeSnoozeMin(doc["alrSnz"].as<int>());
  if (doc["alrSun"].is<int>()) _cfg->alarmSunriseMin = ConfigManager::sanitizeSunriseMin(doc["alrSun"].as<int>());
  if (doc["alarms"].is<JsonArrayConst>()) {
    JsonArrayConst alrArr = doc["alarms"].as<JsonArrayConst>();
    uint8_t idx = 0;
    for (JsonObjectConst a : alrArr) {
      if (idx >= ALARM_SLOT_COUNT) break;
      if (a["en"].is<bool>()) _cfg->alarms[idx].enabled  = a["en"].as<bool>();
      if (a["h"].is<int>())   _cfg->alarms[idx].hour     = (uint8_t)constrain(a["h"].as<int>(), 0, 23);
      if (a["m"].is<int>())   _cfg->alarms[idx].minute   = (uint8_t)constrain(a["m"].as<int>(), 0, 59);
      if (a["d"].is<int>())   _cfg->alarms[idx].daysMask = (uint8_t)(a["d"].as<int>() & 0x7F);
      idx++;
    }
  } else {
    if (doc["alarmEn"].is<bool>()) _cfg->alarms[0].enabled = doc["alarmEn"].as<bool>();
    if (doc["alarmH"].is<int>())   _cfg->alarms[0].hour    = (uint8_t)constrain(doc["alarmH"].as<int>(), 0, 23);
    if (doc["alarmM"].is<int>())   _cfg->alarms[0].minute  = (uint8_t)constrain(doc["alarmM"].as<int>(), 0, 59);
  }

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
  if (doc["calRem10m"].is<bool>())   _cfg->calReminder10m = doc["calRem10m"].as<bool>();

  if (doc["wifiSsid"].is<const char*>()) {
    const char* newSsid = doc["wifiSsid"].as<const char*>();
    const char* newPass = doc["wifiPass"].is<const char*>() ? doc["wifiPass"].as<const char*>() : "";
    if (newSsid && newSsid[0] &&
        (strcmp(newSsid, _cfg->wifiSsid) != 0 || (newPass[0] && strcmp(newPass, _cfg->wifiPass) != 0))) {
      if (ConfigManager::upsertWifiNetwork(*_cfg, newSsid, newPass, true)) {
        wifiChanged = true;
      }
    }
  }

  _cfgMgr->save(*_cfg);

  _flags.settingsChanged = true;
  _flags.wifiChanged     |= wifiChanged;
  _flags.wifiSwitchRequested |= wifiChanged;
  _flags.weatherChanged  |= weatherChanged;
  _flags.rotationChanged |= rotChanged;

  _server.send(200, "application/json", "{\"ok\":true,\"reboot\":false}");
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
  static char out[2048];
  ConfigManager::exportBackupJson(*_cfg, out, sizeof(out));
  _server.sendHeader("Content-Disposition", "attachment; filename=\"svegliamimo_config.json\"");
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
