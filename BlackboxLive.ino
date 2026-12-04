#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_LSM6DSOX.h>

// Nano ESP32 printed pin labels. Sensor uses I2C; SD uses SPI.
const char *AP_NAME = "Motorcycle-Blackbox";
const char *AP_PASSWORD = "Blackbox123";
const uint32_t SAMPLE_MS = 20;  // Target 50 Hz, best effort, not hard real time.
const uint32_t STREAM_MS = 100; // Latest sample at 10 Hz.
Adafruit_LSM6DSOX imu;
WebServer server(80);
WebSocketsServer socketServer(81);
File logFile;
bool imuOK = false, recording = false;
const char *sdState = "Unavailable";
char logName[24] = "";
char pending[4096];
size_t pendingSize = 0;
uint32_t lastSample = 0, lastStream = 0, lastFlush = 0;
uint32_t samples = 0, missedSlots = 0, sampleTime = 0;
float ax = 0, ay = 0, az = 0, gx = 0, gy = 0, gz = 0;

const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Motorcycle Blackbox</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#0c1420;color:#eaf1fa;font:16px system-ui,sans-serif}
main{max-width:1160px;margin:auto;padding:30px}h1{font-size:32px;margin:6px 0}p{color:#a9bdd3}
.eyebrow{font-size:12px;letter-spacing:3px;color:#63d8c2}.cards{display:flex;gap:12px;flex-wrap:wrap;margin:24px 0}
.card,section{background:#152233;border:1px solid #293b50;border-radius:14px;padding:18px}
.card{flex:1;min-width:160px}.card small{display:block;color:#a9bdd3;margin-bottom:8px}
section{margin:18px 0}h2{font-size:18px;margin:0 0 12px}canvas{width:100%;height:240px;display:block}
button{background:#63d8c2;color:#0c1420;border:0;border-radius:8px;padding:11px 16px;font-weight:700;cursor:pointer;margin:4px}
button.secondary{background:#2d435b;color:#fff}button:disabled{opacity:.5;cursor:default}
label{margin-right:18px;font-size:14px}#notice{min-height:24px;color:#ffca7a}.values{font:14px ui-monospace,monospace;color:#a9bdd3;margin-top:8px}
footer{color:#a9bdd3;font-size:13px;margin-top:20px}
</style><main><div class="eyebrow">MOTORCYCLE BLACKBOX / LIVE TELEMETRY</div>
<h1>Motion, in real time.</h1><p>LSM6DSOX sensor · SD recording · Local Wi-Fi</p>
<div class="cards"><div class="card"><small>Connection</small><strong id="connection">Connecting...</strong></div>
<div class="card"><small>Sensor</small><strong id="sensor">Waiting...</strong></div>
<div class="card"><small>SD recording</small><strong id="sd">Waiting...</strong></div>
<div class="card"><small>Sample time</small><strong id="elapsed">--</strong></div></div>
<div><button id="pause">Pause display</button><button class="secondary" id="clear">Clear graphs</button>
<button class="secondary" id="stop" disabled>Stop recording</button></div>
<p id="notice" role="status"></p>
<div><label style="color:#63d8c2"><input type="checkbox" data-axis="0" checked> X axis</label>
<label style="color:#ffca7a"><input type="checkbox" data-axis="1" checked> Y axis</label>
<label style="color:#a9a0ff"><input type="checkbox" data-axis="2" checked> Z axis</label></div>
<section><h2>Acceleration · m/s²</h2><canvas id="accel"></canvas><div id="av" class="values">Waiting for readings</div></section>
<section><h2>Angular velocity · °/s</h2><canvas id="gyro"></canvas><div id="gv" class="values">Waiting for readings</div></section>
<footer>Last 30 seconds · Live updates: 10 Hz · SD target: 50 Hz (best effort)<br>
Acceleration includes gravity. Angular velocity is rotation rate, not lean angle.<br>
Log: <span id="file">--</span> · Samples: <span id="count">0</span> · Missed sample slots: <span id="missed">0</span></footer>
<script>
const $=id=>document.getElementById(id), colors=['#63d8c2','#ffca7a','#a9a0ff'];
let history=[], enabled=[true,true,true], paused=false, lastReceived=0, lastTime=-1, ws;
function draw(id,key,minRange){
 const c=$(id), box=c.getBoundingClientRect(), dpr=window.devicePixelRatio||1;
 c.width=Math.round(box.width*dpr);c.height=Math.round(box.height*dpr);
 const ctx=c.getContext('2d');ctx.scale(dpr,dpr);
 const w=box.width,h=box.height,left=57,right=w-14,top=15,bottom=h-30;
 let extent=minRange;
 history.forEach(s=>s[key].forEach((v,i)=>{if(enabled[i])extent=Math.max(extent,Math.abs(v)*1.15)}));
 const y=v=>top+(extent-v)/(2*extent)*(bottom-top);
 ctx.font='12px system-ui';ctx.lineWidth=1;
 for(let n=0;n<=4;n++){let v=extent-n*extent/2,yy=y(v);ctx.strokeStyle='#2a3c50';ctx.beginPath();ctx.moveTo(left,yy);ctx.lineTo(right,yy);ctx.stroke();ctx.fillStyle='#a9bdd3';ctx.fillText(v.toFixed(1),3,yy+4)}
 ctx.fillStyle='#a9bdd3';ctx.fillText('-30 s',left,h-6);ctx.fillText('now',right-26,h-6);
 if(!history.length)return;
 const latest=history[history.length-1].t;
 for(let i=0;i<3;i++){if(!enabled[i])continue;ctx.strokeStyle=colors[i];ctx.lineWidth=2;ctx.beginPath();let previous=null;
 history.forEach(s=>{const x=left+(1-(latest-s.t)/30000)*(right-left),yy=y(s[key][i]);if(previous===null||s.t-previous>500)ctx.moveTo(x,yy);else ctx.lineTo(x,yy);previous=s.t});ctx.stroke()}
}
function render(){draw('accel','a',12);draw('gyro','g',20)}
function connect(){
 ws=new WebSocket('ws://'+location.hostname+':81/');
 ws.onmessage=e=>{let s;try{s=JSON.parse(e.data)}catch{return}
 lastReceived=Date.now();$('connection').textContent='Live';$('sensor').textContent=s.imu?'Connected':'Not detected';
 $('sd').textContent=s.sd;$('stop').disabled=!s.recording;$('elapsed').textContent=(s.t/1000).toFixed(1)+' s';
 $('file').textContent=s.file||'None';$('count').textContent=s.count;$('missed').textContent=s.missed;
 if(s.t<lastTime)history=[];lastTime=s.t;
 if(!paused&&s.imu){history.push(s);history=history.filter(p=>s.t-p.t<=30000).slice(-301);
 $('av').textContent=s.a.map((v,i)=>'XYZ'[i]+': '+v.toFixed(3)).join('    ');
 $('gv').textContent=s.g.map((v,i)=>'XYZ'[i]+': '+v.toFixed(3)).join('    ');render()}};
 ws.onclose=()=>{$('connection').textContent='Reconnecting...';$('stop').disabled=true;setTimeout(connect,1500)};
 ws.onerror=()=>ws.close();
}
$('pause').onclick=()=>{paused=!paused;$('pause').textContent=paused?'Resume display':'Pause display'};
$('clear').onclick=()=>{history=[];render()};
document.querySelectorAll('[data-axis]').forEach(c=>c.onchange=()=>{enabled[Number(c.dataset.axis)]=c.checked;render()});
$('stop').onclick=async()=>{if(!confirm('Close the current SD log? Reset the Nano to start a new log.'))return;
 $('stop').disabled=true;try{const r=await fetch('/stop',{method:'POST'});$('notice').textContent=await r.text()}catch{$('notice').textContent='Stop not confirmed. Reconnect and try again.'}};
setInterval(()=>{if(lastReceived&&Date.now()-lastReceived>2500){$('connection').textContent='No recent data';$('stop').disabled=true}},1000);
window.addEventListener('resize',render);render();connect();
</script></main></html>
)HTML";

void failLog() {
  recording = false;
  sdState = "Write error";
  pendingSize = 0;
  if (logFile) logFile.close();
  Serial.println("SD write error; live display continues.");
}

bool writePending() {
  if (!recording) return false;
  if (pendingSize && logFile.write((const uint8_t *)pending, pendingSize) != pendingSize) {
    failLog();
    return false;
  }
  pendingSize = 0;
  return true;
}

void startLog() {
  SPI.begin(A3, A2, A1, A0);
  if (!SD.begin(A0, SPI, 1000000)) {
    Serial.println("SD initialization failed; live display continues.");
    return;
  }
  bool found = false;
  for (unsigned int i = 1; i <= 9999; i++) {
    snprintf(logName, sizeof(logName), "/LOG%04u.csv", i);
    if (!SD.exists(logName)) { found = true; break; }
  }
  if (!found) { sdState = "Log names full"; return; }
  logFile = SD.open(logName, FILE_WRITE);
  if (!logFile) { sdState = "Open error"; return; }
  const char *header = "time_ms,ax_m_s2,ay_m_s2,az_m_s2,gx_deg_s,gy_deg_s,gz_deg_s\n";
  if (logFile.print(header) != strlen(header)) { failLog(); return; }
  logFile.flush();
  recording = true;
  sdState = "Recording";
  Serial.print("Logging to "); Serial.println(logName);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(A4, A5);
  // Both possible I2C addresses are supported.
  imuOK = imu.begin_I2C(0x6A, &Wire);
  if (!imuOK) imuOK = imu.begin_I2C(0x6B, &Wire);
  if (imuOK) {
    imu.setAccelRange(LSM6DS_ACCEL_RANGE_8_G);
    imu.setGyroRange(LSM6DS_GYRO_RANGE_1000_DPS);
    imu.setAccelDataRate(LSM6DS_RATE_104_HZ);
    imu.setGyroDataRate(LSM6DS_RATE_104_HZ);
    startLog();
  } else {
    sdState = "No sensor; not recording";
    Serial.println("LSM6DSOX not detected. Check A4/A5 and sensor power.");
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
  if (!WiFi.softAP(AP_NAME, AP_PASSWORD)) Serial.println("Wi-Fi AP failed.");
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", PAGE); });
  server.on("/stop", HTTP_POST, []() {
    if (!recording) { server.send(200,"text/plain","Not recording. Reset the Nano to start a new log."); return; }
    if (!writePending()) { server.send(500,"text/plain","SD write failed; log may be incomplete."); return; }
    logFile.flush();
    logFile.close();
    recording = false;
    sdState = "Stopped";
    server.send(200,"text/plain","Log closed. Power off before removing the card. Reset to start a new log.");
  });
  server.begin();
  socketServer.begin();
  Serial.print("Connect laptop to "); Serial.println(AP_NAME);
  Serial.print("Open http://"); Serial.println(WiFi.softAPIP());
  lastSample = lastStream = lastFlush = millis();
}

void loop() {
  server.handleClient();
  socketServer.loop();
  uint32_t now = millis();
  uint32_t delta = now - lastSample;
  if (imuOK && delta >= SAMPLE_MS) {
    // Do not fabricate catch-up samples after slow SD/network operations.
    missedSlots += delta / SAMPLE_MS - 1;
    lastSample = now;
    sensors_event_t a, g, temp;
    if (imu.getEvent(&a, &g, &temp)) {
      sampleTime = now;
      ax=a.acceleration.x; ay=a.acceleration.y; az=a.acceleration.z;
      const float RAD_TO_DEGREES = 57.2957795f;
      gx=g.gyro.x*RAD_TO_DEGREES; gy=g.gyro.y*RAD_TO_DEGREES; gz=g.gyro.z*RAD_TO_DEGREES;
      samples++;
      if (recording) {
        char row[180];
        int n=snprintf(row,sizeof(row),"%lu,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",
          (unsigned long)sampleTime,ax,ay,az,gx,gy,gz);
        if (n > 0 && (size_t)n < sizeof(row)) {
          if (pendingSize+(size_t)n > sizeof(pending)) writePending();
          if (recording) { memcpy(pending+pendingSize,row,n); pendingSize+=n; }
        } else failLog();
      }
    } else {
      imuOK=false;
      if (recording && writePending()) { logFile.flush(); logFile.close(); recording=false; sdState="Stopped: sensor error"; }
      Serial.println("Sensor read failed. Reset after checking connections.");
    }
  }
  if (recording && now-lastFlush >= 1000) {
    lastFlush=now;
    if (writePending()) logFile.flush();
  }
  if (now-lastStream >= STREAM_MS) {
    lastStream=now;
    char message[512];
    snprintf(message,sizeof(message),
      "{\"t\":%lu,\"a\":[%.4f,%.4f,%.4f],\"g\":[%.4f,%.4f,%.4f],\"imu\":%s,\"recording\":%s,\"sd\":\"%s\",\"file\":\"%s\",\"count\":%lu,\"missed\":%lu}",
      (unsigned long)sampleTime,ax,ay,az,gx,gy,gz,imuOK?"true":"false",recording?"true":"false",sdState,logName,
      (unsigned long)samples,(unsigned long)missedSlots);
    socketServer.broadcastTXT(message);
  }
  delay(1);
}
