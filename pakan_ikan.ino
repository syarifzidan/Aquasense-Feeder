// ============================================================
//  Pakan Ikan Otomatis - Kelompok 9
//  Web-controlled automatic fish feeder
//  ESP32 + RTC DS1307 + Servo + WiFi Web Server
// ============================================================

#define BLYNK_PRINT Serial
#define BLYNK_TEMPLATE_ID   "TMPL6yfOzj5ie"
#define BLYNK_TEMPLATE_NAME "Pakan Ikan Otomatis Kelompok 9"
#define BLYNK_AUTH_TOKEN    "dkM6VNMZvgCujYbJNQ0lrRDHnNUwrERG"

#include <WiFi.h>
#include <WiFiClient.h>
#include <WebServer.h>
#include <BlynkSimpleEsp32.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <RTClib.h>

// ---------- WiFi credentials ----------
char ssid[] = "FBI_surveillance_van";
char pass[] = "Fortnite69";

// ---------- Hardware ----------
#define SERVO_PIN 5
Servo servoMotor;
RTC_DS1307 rtc;
WebServer server(80);

// ---------- Feeding schedule ----------
// Supports up to 10 scheduled feeding times
struct FeedTime {
  int hour;
  int minute;
  bool active;
  bool firedToday; // prevents duplicate triggers within same minute
};

#define MAX_SCHEDULES 10
FeedTime schedules[MAX_SCHEDULES];
int scheduleCount = 0;

// ---------- Settings ----------
int servoDuration = 2000; // ms servo stays open
bool feedNow = false;     // set by web button

// ---------- Blynk timer ----------
BlynkTimer timer;

// ---------- Activity log (last 5 entries) ----------
#define LOG_SIZE 5
String activityLog[LOG_SIZE];
int logIndex = 0;

void addLog(String msg) {
  DateTime now = rtc.now();
  char ts[9];
  sprintf(ts, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  activityLog[logIndex % LOG_SIZE] = String(ts) + "|" + msg;
  logIndex++;
}

// ============================================================
//  Servo / Feeding logic
// ============================================================
void beriPakan() {
  Serial.println("[PAKAN] Memberi pakan...");
  Blynk.virtualWrite(V3, "Memberi pakan ikan...");
  servoMotor.write(0);
  delay(servoDuration);
  servoMotor.write(90);
  Blynk.virtualWrite(V3, "Ikan telah diberi pakan!");
  addLog("Pakan diberikan");
  delay(1000);
  Blynk.virtualWrite(V3, "Menunggu...");
}

// ============================================================
//  HTML Page (served from ESP32)
// ============================================================
String buildHTML() {
  DateTime now = rtc.now();

  // Build schedule JSON array for the page
  String schedJSON = "[";
  for (int i = 0; i < scheduleCount; i++) {
    if (i > 0) schedJSON += ",";
    char buf[12];
    sprintf(buf, "{\"h\":%d,\"m\":%d}", schedules[i].hour, schedules[i].minute);
    schedJSON += buf;
  }
  schedJSON += "]";

  char nowBuf[9];
  sprintf(nowBuf, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());

  String html = R"rawhtml(<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Pakan Ikan Otomatis</title>
<style>
  @import url('https://fonts.googleapis.com/css2?family=IBM+Plex+Mono:wght@400;500&family=Syne:wght@400;600;700&display=swap');
  *{box-sizing:border-box;margin:0;padding:0}
  :root{
    --bg:#0d1117;--surface:#161b22;--surface2:#1c2330;--border:#30363d;
    --accent:#00e5a0;--accent2:#00b37d;--text:#e6edf3;--muted:#8b949e;
    --warn:#f7b955;--danger:#f85149;
  }
  body{background:var(--bg);color:var(--text);font-family:'Syne',sans-serif;min-height:100vh;padding:0}
  .shell{max-width:640px;margin:0 auto;padding:1.5rem 1rem 3rem}
  .header{display:flex;align-items:center;justify-content:space-between;margin-bottom:1.5rem;padding-bottom:1rem;border-bottom:1px solid var(--border)}
  .logo{display:flex;align-items:center;gap:10px}
  .fish-icon{width:36px;height:36px;background:var(--accent);border-radius:10px;display:flex;align-items:center;justify-content:center;font-size:20px}
  .title{font-size:19px;font-weight:700;letter-spacing:-0.3px}
  .subtitle{font-size:12px;color:var(--muted);font-family:'IBM Plex Mono',monospace;margin-top:2px}
  .status-pill{display:flex;align-items:center;gap:6px;background:var(--surface2);border:1px solid var(--border);border-radius:20px;padding:5px 14px;font-size:12px;font-family:'IBM Plex Mono',monospace}
  .dot{width:7px;height:7px;border-radius:50%;background:var(--accent);box-shadow:0 0 6px var(--accent);animation:pulse 2s infinite}
  @keyframes pulse{0%,100%{opacity:1}50%{opacity:0.4}}
  .grid3{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-bottom:1.25rem}
  .card{background:var(--surface);border:1px solid var(--border);border-radius:12px;padding:1rem}
  .card-label{font-size:11px;color:var(--muted);font-family:'IBM Plex Mono',monospace;letter-spacing:0.5px;margin-bottom:6px}
  .card-val{font-size:28px;font-weight:700;font-family:'IBM Plex Mono',monospace;color:var(--accent);letter-spacing:-1px}
  .card-unit{font-size:12px;color:var(--muted);margin-left:3px;font-weight:400}
  .section{background:var(--surface);border:1px solid var(--border);border-radius:12px;padding:1.25rem;margin-bottom:1rem}
  .section-title{font-size:11px;font-weight:600;color:var(--muted);letter-spacing:1.5px;text-transform:uppercase;margin-bottom:1rem}
  .schedule-list{display:flex;flex-direction:column;gap:6px;margin-bottom:12px}
  .sch-item{display:flex;align-items:center;justify-content:space-between;background:var(--surface2);border:1px solid var(--border);border-radius:8px;padding:8px 12px}
  .sch-time{font-family:'IBM Plex Mono',monospace;font-size:17px;font-weight:500}
  .sch-badge{font-size:11px;padding:3px 8px;border-radius:20px;background:rgba(0,229,160,0.1);border:1px solid rgba(0,229,160,0.3);color:var(--accent);font-family:'IBM Plex Mono',monospace}
  .rem-btn{background:rgba(248,81,73,0.08);border:1px solid rgba(248,81,73,0.25);border-radius:8px;padding:6px 12px;color:var(--danger);font-size:12px;cursor:pointer;font-family:'Syne',sans-serif}
  .add-row{display:flex;align-items:center;gap:8px;flex-wrap:wrap}
  .time-box{background:var(--surface2);border:1px solid var(--border);border-radius:8px;padding:7px 10px;font-family:'IBM Plex Mono',monospace;font-size:18px;font-weight:500;color:var(--text);width:60px;text-align:center;outline:none}
  .time-box:focus{border-color:var(--accent)}
  .colon{font-size:20px;font-weight:500;color:var(--muted);font-family:'IBM Plex Mono',monospace}
  .add-btn{background:rgba(0,229,160,0.1);border:1px solid rgba(0,229,160,0.3);border-radius:8px;padding:8px 18px;color:var(--accent);font-size:13px;font-family:'Syne',sans-serif;font-weight:600;cursor:pointer}
  .dur-row{display:flex;align-items:center;gap:12px}
  .dur-slider{flex:1;accent-color:var(--accent);height:4px}
  .dur-val{font-family:'IBM Plex Mono',monospace;font-size:14px;font-weight:500;min-width:56px;color:var(--accent)}
  .feed-btn{width:100%;padding:14px;background:var(--accent);border:none;border-radius:10px;color:#0d1117;font-size:15px;font-weight:700;font-family:'Syne',sans-serif;cursor:pointer;letter-spacing:-0.2px;margin-bottom:1rem;transition:background 0.15s}
  .feed-btn:hover{background:var(--accent2)}
  .save-btn{width:100%;padding:11px;background:transparent;border:1px solid var(--accent);border-radius:10px;color:var(--accent);font-size:14px;font-weight:600;font-family:'Syne',sans-serif;cursor:pointer;margin-bottom:1rem}
  .log-entry{display:flex;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid var(--border);font-size:13px}
  .log-entry:last-child{border-bottom:none}
  .log-ts{font-family:'IBM Plex Mono',monospace;color:var(--muted);font-size:12px;min-width:58px}
  .log-ok{color:var(--accent);font-size:10px;font-weight:600;border:1px solid rgba(0,229,160,0.3);border-radius:4px;padding:2px 6px;font-family:'IBM Plex Mono',monospace;white-space:nowrap}
  .empty{color:var(--muted);font-size:13px;font-family:'IBM Plex Mono',monospace;text-align:center;padding:12px 0}
  .toast{position:fixed;bottom:20px;left:50%;transform:translateX(-50%);background:var(--accent);color:#0d1117;padding:10px 24px;border-radius:20px;font-weight:700;font-size:14px;opacity:0;transition:opacity 0.3s;pointer-events:none}
</style>
</head>
<body>
<div class="shell">

  <div class="header">
    <div class="logo">
      <div class="fish-icon">🐟</div>
      <div>
        <div class="title">Pakan Ikan Otomatis</div>
        <div class="subtitle" id="ipLine">Kelompok 9</div>
      </div>
    </div>
    <div class="status-pill"><div class="dot"></div> Online</div>
  </div>

  <!-- Live clock -->
  <div class="grid3">
    <div class="card"><div class="card-label">JAM</div><div class="card-val" id="cH">--<span class="card-unit">h</span></div></div>
    <div class="card"><div class="card-label">MENIT</div><div class="card-val" id="cM">--<span class="card-unit">m</span></div></div>
    <div class="card"><div class="card-label">DETIK</div><div class="card-val" id="cS">--<span class="card-unit">s</span></div></div>
  </div>

  <!-- Schedule -->
  <div class="section">
    <div class="section-title">Jadwal Pemberian Pakan</div>
    <div class="schedule-list" id="schedList"></div>
    <div class="add-row">
      <input class="time-box" type="number" id="inH" min="0" max="23" value="07">
      <span class="colon">:</span>
      <input class="time-box" type="number" id="inM" min="0" max="59" value="00">
      <button class="add-btn" onclick="addSched()">+ Tambah</button>
    </div>
  </div>

  <!-- Servo duration -->
  <div class="section">
    <div class="section-title">Durasi Buka Servo</div>
    <div class="dur-row">
      <input type="range" class="dur-slider" min="500" max="5000" step="500" value="2000" id="durSlider"
        oninput="document.getElementById('durVal').textContent=this.value+'ms'">
      <span class="dur-val" id="durVal">2000ms</span>
    </div>
  </div>

  <button class="save-btn" onclick="saveAll()">💾 Simpan Jadwal ke ESP32</button>
  <button class="feed-btn" onclick="feedNow()">🚀 Beri Pakan Sekarang</button>

  <!-- Log -->
  <div class="section">
    <div class="section-title">Log Aktivitas</div>
    <div id="logList"><div class="empty">Belum ada aktivitas</div></div>
  </div>
</div>
<div class="toast" id="toast"></div>

<script>
  function pad(n){return String(n).padStart(2,'0')}

  // ---- Clock polling ----
  function fetchStatus(){
    fetch('/status').then(r=>r.json()).then(d=>{
      document.getElementById('cH').innerHTML=pad(d.hour)+'<span class="card-unit">h</span>';
      document.getElementById('cM').innerHTML=pad(d.minute)+'<span class="card-unit">m</span>';
      document.getElementById('cS').innerHTML=pad(d.second)+'<span class="card-unit">s</span>';
      renderLog(d.log);
    }).catch(()=>{});
  }
  setInterval(fetchStatus, 1000);
  fetchStatus();

  // ---- Schedule UI ----
  var scheds = )rawhtml";

  html += schedJSON;

  html += R"rawhtml(;

  function renderSchedules(){
    var list=document.getElementById('schedList');
    list.innerHTML='';
    if(scheds.length===0){
      list.innerHTML='<div class="empty">Belum ada jadwal</div>';
      return;
    }
    scheds.forEach(function(s,i){
      var d=document.createElement('div');
      d.className='sch-item';
      d.innerHTML='<span class="sch-time">'+pad(s.h)+':'+pad(s.m)+'</span>'
        +'<span class="sch-badge">aktif</span>'
        +'<button class="rem-btn" onclick="removeSched('+i+')">hapus</button>';
      list.appendChild(d);
    });
  }

  function addSched(){
    var h=parseInt(document.getElementById('inH').value);
    var m=parseInt(document.getElementById('inM').value);
    if(isNaN(h)||isNaN(m)||h<0||h>23||m<0||m>59){showToast('Waktu tidak valid!');return;}
    for(var i=0;i<scheds.length;i++){
      if(scheds[i].h===h&&scheds[i].m===m){showToast('Jadwal sudah ada!');return;}
    }
    scheds.push({h:h,m:m});
    scheds.sort(function(a,b){return a.h*60+a.m-(b.h*60+b.m);});
    renderSchedules();
  }

  function removeSched(i){
    scheds.splice(i,1);
    renderSchedules();
  }

  function saveAll(){
    var dur=parseInt(document.getElementById('durSlider').value);
    var body=JSON.stringify({schedules:scheds,duration:dur});
    fetch('/save',{method:'POST',headers:{'Content-Type':'application/json'},body:body})
      .then(r=>r.json()).then(d=>{
        if(d.ok) showToast('✓ Jadwal tersimpan!');
        else showToast('Gagal menyimpan');
      }).catch(()=>showToast('Koneksi gagal'));
  }

  function feedNow(){
    fetch('/feed',{method:'POST'})
      .then(r=>r.json()).then(d=>{
        if(d.ok) showToast('✓ Pakan diberikan!');
        else showToast('Gagal!');
      }).catch(()=>showToast('Koneksi gagal'));
  }

  function renderLog(entries){
    var list=document.getElementById('logList');
    if(!entries||entries.length===0){list.innerHTML='<div class="empty">Belum ada aktivitas</div>';return;}
    list.innerHTML='';
    entries.forEach(function(e){
      var parts=e.split('|');
      var d=document.createElement('div');
      d.className='log-entry';
      d.innerHTML='<span class="log-ts">'+(parts[0]||'')+'</span>'
        +'<span style="flex:1">'+(parts[1]||e)+'</span>'
        +'<span class="log-ok">OK</span>';
      list.appendChild(d);
    });
  }

  function showToast(msg){
    var t=document.getElementById('toast');
    t.textContent=msg; t.style.opacity=1;
    setTimeout(function(){t.style.opacity=0;},2200);
  }

  renderSchedules();

  // Pre-fill duration from server value
  var initDur=)rawhtml";

  html += String(servoDuration);

  html += R"rawhtml(;
  document.getElementById('durSlider').value=initDur;
  document.getElementById('durVal').textContent=initDur+'ms';
</script>
</body>
</html>)rawhtml";

  return html;
}

// ============================================================
//  Web Server Handlers
// ============================================================

// GET /  → serve dashboard
void handleRoot() {
  server.send(200, "text/html", buildHTML());
}

// GET /status  → JSON with current time + log
void handleStatus() {
  DateTime now = rtc.now();

  String logJSON = "[";
  int total = min(logIndex, LOG_SIZE);
  for (int i = 0; i < total; i++) {
    int idx = (logIndex - total + i + LOG_SIZE * 2) % LOG_SIZE;
    if (i > 0) logJSON += ",";
    logJSON += "\"" + activityLog[idx] + "\"";
  }
  logJSON += "]";

  String json = "{";
  json += "\"hour\":" + String(now.hour()) + ",";
  json += "\"minute\":" + String(now.minute()) + ",";
  json += "\"second\":" + String(now.second()) + ",";
  json += "\"log\":" + logJSON;
  json += "}";

  server.send(200, "application/json", json);
}

// POST /save  → update schedule + duration
// Body example: {"schedules":[{"h":7,"m":0},{"h":12,"m":0}],"duration":2000}
void handleSave() {
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  String body = server.arg("plain");

  // Simple manual JSON parsing (no external library needed)
  scheduleCount = 0;
  servoDuration = 2000;

  // Parse duration
  int durIdx = body.indexOf("\"duration\":");
  if (durIdx >= 0) {
    int start = durIdx + 11;
    int end = body.indexOf(',', start);
    if (end < 0) end = body.indexOf('}', start);
    servoDuration = body.substring(start, end).toInt();
    servoDuration = constrain(servoDuration, 500, 5000);
  }

  // Parse schedules array
  int arrStart = body.indexOf('[');
  int arrEnd   = body.indexOf(']');
  if (arrStart >= 0 && arrEnd > arrStart) {
    String arr = body.substring(arrStart + 1, arrEnd);
    int pos = 0;
    while (pos < arr.length() && scheduleCount < MAX_SCHEDULES) {
      int hIdx = arr.indexOf("\"h\":", pos);
      int mIdx = arr.indexOf("\"m\":", pos);
      if (hIdx < 0 || mIdx < 0) break;
      int hVal = arr.substring(hIdx + 4, arr.indexOf(',', hIdx)).toInt();
      int mEnd = arr.indexOf('}', mIdx);
      int mVal = arr.substring(mIdx + 4, mEnd).toInt();
      schedules[scheduleCount].hour = constrain(hVal, 0, 23);
      schedules[scheduleCount].minute = constrain(mVal, 0, 59);
      schedules[scheduleCount].active = true;
      schedules[scheduleCount].firedToday = false;
      scheduleCount++;
      pos = mEnd + 1;
    }
  }

  Serial.print("[WEB] Jadwal disimpan: ");
  Serial.print(scheduleCount);
  Serial.println(" entri");
  for (int i = 0; i < scheduleCount; i++) {
    Serial.print("  ");
    Serial.print(schedules[i].hour);
    Serial.print(":");
    Serial.println(schedules[i].minute);
  }
  Serial.print("[WEB] Durasi servo: ");
  Serial.println(servoDuration);

  server.send(200, "application/json", "{\"ok\":true}");
}

// POST /feed  → immediate manual feed
void handleFeedNow() {
  feedNow = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

// ============================================================
//  Blynk timer callback: push time to Blynk app
// ============================================================
void sendTimeToBlynk() {
  DateTime now = rtc.now();
  Blynk.virtualWrite(V0, now.hour());
  Blynk.virtualWrite(V1, now.minute());
  Blynk.virtualWrite(V2, now.second());
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== SETUP MULAI ===");

  // Servo
  servoMotor.attach(SERVO_PIN);
  servoMotor.write(90); // closed position
  Serial.println("[OK] Servo");

  // RTC
  Wire.begin();
  if (!rtc.begin()) {
    Serial.println("[ERR] RTC tidak terdeteksi!");
  } else {
    Serial.println("[OK] RTC");
    // Only set time on first boot (when RTC has not been set)
    if (!rtc.isrunning()) {
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
      Serial.println("[OK] RTC waktu di-set dari compile time");
    }
    DateTime t = rtc.now();
    Serial.printf("[RTC] %02d:%02d:%02d\n", t.hour(), t.minute(), t.second());
  }

  // WiFi
  Serial.print("[WiFi] Menghubungkan ke ");
  Serial.println(ssid);
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("[WiFi] Terhubung! IP: ");
  Serial.println(WiFi.localIP());

  // Blynk (non-blocking: doesn't stall if server unreachable)
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect(3000);
  Blynk.virtualWrite(V3, "Menunggu...");

  // Blynk timer
  timer.setInterval(1000L, sendTimeToBlynk);

  // Web server routes
  server.on("/",      HTTP_GET,  handleRoot);
  server.on("/status",HTTP_GET,  handleStatus);
  server.on("/save",  HTTP_POST, handleSave);
  server.on("/feed",  HTTP_POST, handleFeedNow);
  server.begin();
  Serial.println("[OK] Web server berjalan");

  // Default schedule: 07:00 dan 12:00
  schedules[0] = {7, 0, true, false};
  schedules[1] = {12, 0, true, false};
  scheduleCount = 2;

  Serial.println("=== SETUP SELESAI ===");
  Serial.print("Buka browser: http://");
  Serial.println(WiFi.localIP());
}

// ============================================================
//  LOOP
// ============================================================
void loop() {
  server.handleClient();

  if (Blynk.connected()) {
    Blynk.run();
    timer.run();
  }

  // Manual feed trigger from web
  if (feedNow) {
    feedNow = false;
    Serial.println("[FEED] Manual feed dari web!");
    beriPakan();
  }

  // Check scheduled feedings
  DateTime now = rtc.now();
  for (int i = 0; i < scheduleCount; i++) {
    if (!schedules[i].active) continue;
    if (now.hour() == schedules[i].hour && now.minute() == schedules[i].minute) {
      if (!schedules[i].firedToday) {
        Serial.print("[FEED] Jadwal terpenuhi: ");
        Serial.print(schedules[i].hour);
        Serial.print(":");
        Serial.println(schedules[i].minute);
        beriPakan();
        schedules[i].firedToday = true;
      }
    }
  }

  // Reset all firedToday at midnight
  if (now.hour() == 0 && now.minute() == 0) {
    for (int i = 0; i < scheduleCount; i++) {
      schedules[i].firedToday = false;
    }
  }

  delay(500);
}
