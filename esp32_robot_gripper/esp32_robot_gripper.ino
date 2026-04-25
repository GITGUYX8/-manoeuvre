/*
 * ╔══════════════════════════════════════════════════════╗
 * ║   ESP32 Pick & Drop Robot Controller                ║
 * ║   Motors (2x DC via BTS7960) + Servos (Gripper+Arm) ║
 * ╚══════════════════════════════════════════════════════╝
 *
 * WIRING:
 *  DC Motors (BTS7960 / L298N style):
 *    RPWM1 → GPIO 12   (Motor 1 forward)
 *    LPWM1 → GPIO 14   (Motor 1 backward)
 *    RPWM2 → GPIO 33   (Motor 2 forward)
 *    LPWM2 → GPIO 32   (Motor 2 backward)
 *
 *  Servos:
 *    SERVO_GRIPPER → GPIO 18  (jaw open/close  0°=closed, 90°=open)
 *    SERVO_ARM     → GPIO 19  (arm up/down      0°=down,   180°=up)
 *
 * LIBRARIES (install via Library Manager):
 *   WebSockets by Markus Sattler  (v2.x)
 *   ArduinoJson                   (v6.x)
 *   ESP32Servo
 *
 * USAGE:
 *   1. Flash to ESP32
 *   2. Connect WiFi: "ESP32-Robot"  (no password)
 *   3. Browser → http://192.168.4.1
 */

#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>

// ─── PIN DEFINITIONS ──────────────────────────────────
#define RPWM1          34
#define LPWM1          35
#define RPWM2          33
#define LPWM2          32

#define SERVO_GRIPPER_PIN  19    // jaw open / close
#define SERVO_ARM_PIN      18   // arm up / down

// ─── SERVO ANGLE LIMITS ───────────────────────────────
#define GRIPPER_CLOSED   10     // degrees – jaws clamped
#define GRIPPER_OPEN     90     // degrees – jaws open
#define ARM_DOWN          0     // degrees – arm lowered
#define ARM_UP          170     // degrees – arm raised

// ─── WiFi AP CONFIG ───────────────────────────────────
const char* AP_SSID     = "ESP32-Robot";
const char* AP_PASSWORD = "";          // leave blank = open network

// ─── GLOBALS ──────────────────────────────────────────
WiFiServer       httpServer(80);
WebSocketsServer webSocket(81);

Servo servoGripper;
Servo servoArm;

int gripperAngle = GRIPPER_OPEN;
int armAngle     = ARM_DOWN;

// ══════════════════════════════════════════════════════
//  EMBEDDED HTML/CSS/JS  (served at http://192.168.4.1)
// ══════════════════════════════════════════════════════
const char WEBPAGE[] PROGMEM = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
<title>Robot Controller</title>
<style>
@import url('https://fonts.googleapis.com/css2?family=Rajdhani:wght@400;600;700&family=Share+Tech+Mono&display=swap');

:root {
  --bg:       #080c10;
  --surface:  #0f1620;
  --border:   #1a2a3a;
  --accent:   #00e5ff;
  --accent2:  #ff6d00;
  --green:    #00e676;
  --red:      #ff1744;
  --text:     #cce4f0;
  --dim:      #3d5a70;
  --glow:     rgba(0,229,255,0.15);
}
*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}
html,body{height:100%;background:var(--bg);color:var(--text);font-family:'Rajdhani',sans-serif;overflow-x:hidden}
body::before{content:'';position:fixed;inset:0;
  background:radial-gradient(ellipse 70% 50% at 50% 0%,rgba(0,229,255,0.05),transparent 60%);
  pointer-events:none;z-index:0}

/* ── layout ── */
.page{position:relative;z-index:1;max-width:520px;margin:0 auto;padding:16px 12px 32px}
h1{font-size:22px;font-weight:700;letter-spacing:.15em;text-transform:uppercase;
   color:#fff;text-align:center;margin-bottom:4px}
h1 span{color:var(--accent)}
.subtitle{font-family:'Share Tech Mono',monospace;font-size:10px;letter-spacing:.3em;
          color:var(--dim);text-align:center;margin-bottom:20px}

/* ── status bar ── */
.status-bar{display:flex;align-items:center;gap:8px;
  background:var(--surface);border:1px solid var(--border);border-radius:8px;
  padding:8px 14px;margin-bottom:16px;font-family:'Share Tech Mono',monospace;font-size:11px;color:var(--dim)}
.dot{width:8px;height:8px;border-radius:50%;background:var(--dim);flex-shrink:0;transition:all .3s}
.dot.ok{background:var(--green);box-shadow:0 0 8px var(--green)}
.dot.err{background:var(--red);box-shadow:0 0 8px var(--red)}

/* ── cards ── */
.card{background:var(--surface);border:1px solid var(--border);border-radius:14px;
      padding:20px;margin-bottom:14px;position:relative;overflow:hidden}
.card::before{content:'';position:absolute;top:0;left:20px;right:20px;height:1px;
  background:linear-gradient(90deg,transparent,var(--accent),transparent)}
.card-title{font-size:12px;font-weight:700;letter-spacing:.25em;text-transform:uppercase;
            color:var(--accent);margin-bottom:16px;display:flex;align-items:center;gap:8px}
.card-title svg{opacity:.7}

/* ── D-pad ── */
.dpad{display:grid;grid-template-columns:repeat(3,72px);grid-template-rows:repeat(3,72px);
      gap:6px;justify-content:center;margin:0 auto}
.dpad-btn{background:var(--bg);border:1px solid var(--border);border-radius:10px;
  color:var(--text);font-size:22px;cursor:pointer;
  display:flex;align-items:center;justify-content:center;
  transition:all .12s;user-select:none;touch-action:manipulation}
.dpad-btn:hover{border-color:var(--accent);color:var(--accent);box-shadow:0 0 12px var(--glow)}
.dpad-btn:active,.dpad-btn.pressed{background:rgba(0,229,255,0.1);border-color:var(--accent);
  color:var(--accent);transform:scale(.93);box-shadow:0 0 16px var(--glow)}
.dpad-stop{background:rgba(255,23,68,0.1);border-color:rgba(255,23,68,0.4);color:var(--red)}
.dpad-stop:hover{border-color:var(--red);box-shadow:0 0 12px rgba(255,23,68,0.3)}
.dpad-stop:active,.dpad-stop.pressed{background:rgba(255,23,68,0.2);border-color:var(--red)}
.dpad-empty{visibility:hidden}

/* ── speed ── */
.speed-row{display:flex;align-items:center;gap:12px;margin-top:16px}
.speed-row label{font-family:'Share Tech Mono',monospace;font-size:11px;color:var(--dim);white-space:nowrap}
.speed-row input[type=range]{flex:1;-webkit-appearance:none;height:5px;
  background:var(--border);border-radius:3px;outline:none}
.speed-row input[type=range]::-webkit-slider-runnable-track{
  height:5px;background:linear-gradient(90deg,var(--accent) var(--pct,100%),var(--border) var(--pct,100%));border-radius:3px}
.speed-row input[type=range]::-webkit-slider-thumb{
  -webkit-appearance:none;width:18px;height:18px;border-radius:50%;
  background:var(--bg);border:2px solid var(--accent);cursor:pointer;margin-top:-6.5px}
.speed-val{font-family:'Share Tech Mono',monospace;font-size:13px;color:var(--accent);min-width:30px;text-align:right}

/* ── servo section ── */
.servo-grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.servo-block{}
.servo-name{font-family:'Share Tech Mono',monospace;font-size:10px;letter-spacing:.15em;
            color:var(--dim);margin-bottom:10px;text-transform:uppercase}
.servo-visual{height:56px;display:flex;align-items:center;justify-content:center;
              position:relative;margin-bottom:10px}
.servo-body-svg{width:44px;height:36px}
.servo-angle-disp{position:absolute;right:0;top:0;
  font-family:'Share Tech Mono',monospace;font-size:20px;font-weight:700;
  color:var(--accent);line-height:1}
.servo-angle-disp small{font-size:11px;color:var(--dim)}
.servo-slider{-webkit-appearance:none;width:100%;height:5px;
  background:var(--border);border-radius:3px;outline:none;margin-bottom:10px}
.servo-slider::-webkit-slider-runnable-track{
  height:5px;background:linear-gradient(90deg,var(--accent2) var(--pct,50%),var(--border) var(--pct,50%));border-radius:3px}
.servo-slider::-webkit-slider-thumb{
  -webkit-appearance:none;width:18px;height:18px;border-radius:50%;
  background:var(--bg);border:2px solid var(--accent2);cursor:pointer;margin-top:-6.5px}
.servo-btns{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.sbtn{padding:9px 4px;font-family:'Rajdhani',sans-serif;font-size:12px;font-weight:700;
  letter-spacing:.08em;text-transform:uppercase;background:var(--bg);
  border:1px solid var(--border);border-radius:8px;color:var(--text);cursor:pointer;
  transition:all .12s}
.sbtn:hover{border-color:var(--accent2);color:var(--accent2)}
.sbtn:active{transform:scale(.95);background:rgba(255,109,0,0.1);border-color:var(--accent2)}

/* ── macro buttons ── */
.macro-grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.macro-btn{padding:14px 8px;font-family:'Rajdhani',sans-serif;font-size:13px;font-weight:700;
  letter-spacing:.1em;text-transform:uppercase;background:var(--bg);
  border:1px solid var(--border);border-radius:10px;color:var(--text);cursor:pointer;
  transition:all .15s;display:flex;flex-direction:column;align-items:center;gap:4px}
.macro-btn .icon{font-size:20px}
.macro-btn:hover{border-color:var(--green);color:var(--green);box-shadow:0 0 12px rgba(0,230,118,0.15)}
.macro-btn:active{transform:scale(.96);background:rgba(0,230,118,0.08)}

/* ── keyboard hints ── */
.kbd-row{display:flex;flex-wrap:wrap;gap:6px;margin-top:14px;justify-content:center}
.kbd{font-family:'Share Tech Mono',monospace;font-size:10px;padding:3px 8px;
  background:var(--border);border-radius:4px;color:var(--dim)}
.kbd.active{background:rgba(0,229,255,0.2);color:var(--accent)}
</style>
</head>
<body>
<div class="page">

  <h1>Pick <span>&amp;</span> Drop</h1>
  <div class="subtitle">ESP32 // AP MODE // ROBOT CONTROLLER</div>

  <div class="status-bar">
    <div class="dot" id="dot"></div>
    <span id="statusTxt">Connecting to ESP32…</span>
  </div>

  <!-- ── MOVEMENT ── -->
  <div class="card">
    <div class="card-title">
      <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="10"/><path d="M12 8v8M8 12h8"/></svg>
      Drive
    </div>

    <div class="dpad">
      <div class="dpad-empty"></div>
      <button class="dpad-btn" id="btn-fwd"   ontouchstart="kd('w')" ontouchend="ku('w')"   onmousedown="kd('w')" onmouseup="ku('w')">▲</button>
      <div class="dpad-empty"></div>

      <button class="dpad-btn" id="btn-left"  ontouchstart="kd('a')" ontouchend="ku('a')"   onmousedown="kd('a')" onmouseup="ku('a')">◀</button>
      <button class="dpad-btn dpad-stop" id="btn-stop" onclick="send('robot','stop')">■</button>
      <button class="dpad-btn" id="btn-right" ontouchstart="kd('d')" ontouchend="ku('d')"   onmousedown="kd('d')" onmouseup="ku('d')">▶</button>

      <div class="dpad-empty"></div>
      <button class="dpad-btn" id="btn-back"  ontouchstart="kd('s')" ontouchend="ku('s')"   onmousedown="kd('s')" onmouseup="ku('s')">▼</button>
      <div class="dpad-empty"></div>
    </div>

    <div class="speed-row">
      <label>SPEED</label>
      <input type="range" min="60" max="255" value="200" id="speedSlider" oninput="speedChange(this.value)">
      <span class="speed-val" id="speedVal">200</span>
    </div>

    <div class="kbd-row">
      <span class="kbd" id="k-w">W ▲</span>
      <span class="kbd" id="k-s">S ▼</span>
      <span class="kbd" id="k-a">A ◀</span>
      <span class="kbd" id="k-d">D ▶</span>
      <span class="kbd" id="k-space">SPACE ■</span>
    </div>
  </div>

  <!-- ── SERVOS ── -->
  <div class="card">
    <div class="card-title">
      <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 2L2 7l10 5 10-5-10-5zM2 17l10 5 10-5M2 12l10 5 10-5"/></svg>
      Gripper Arm
    </div>

    <div class="servo-grid">

      <!-- Gripper jaw -->
      <div class="servo-block">
        <div class="servo-name"> Gripper (Jaw)</div>
        <div class="servo-visual">
          <svg class="servo-body-svg" viewBox="0 0 44 36">
            <rect x="6" y="8" width="32" height="20" rx="5" fill="#0f1620" stroke="#1a2a3a" stroke-width="1"/>
            <circle cx="22" cy="18" r="5" fill="#00e5ff" opacity=".7"/>
            <!-- arm -->
            <line id="gArm" x1="22" y1="13" x2="22" y2="3" stroke="#00e5ff" stroke-width="2.5" stroke-linecap="round"/>
          </svg>
          <div class="servo-angle-disp"><span id="gAngleDisp">90</span><small>°</small></div>
        </div>
        <input type="range" class="servo-slider" min="0" max="180" value="90" id="gSlider" oninput="servoMove('gripper',this.value)">
        <div class="servo-btns">
          <button class="sbtn" onclick="servoSet('gripper',10)">Close</button>
          <button class="sbtn" onclick="servoSet('gripper',90)">Open</button>
        </div>
      </div>

      <!-- Arm lift -->
      <div class="servo-block">
        <div class="servo-name">   Arm (Lift)</div>
        <div class="servo-visual">
          <svg class="servo-body-svg" viewBox="0 0 44 36">
            <rect x="6" y="8" width="32" height="20" rx="5" fill="#0f1620" stroke="#1a2a3a" stroke-width="1"/>
            <circle cx="22" cy="18" r="5" fill="#ff6d00" opacity=".7"/>
            <line id="aArm" x1="22" y1="13" x2="22" y2="3" stroke="#ff6d00" stroke-width="2.5" stroke-linecap="round"/>
          </svg>
          <div class="servo-angle-disp" style="color:var(--accent2)"><span id="aAngleDisp">0</span><small>°</small></div>
        </div>
        <input type="range" class="servo-slider" min="0" max="180" value="0" id="aSlider" oninput="servoMove('arm',this.value)">
        <div class="servo-btns">
          <button class="sbtn" onclick="servoSet('arm',0)">Down</button>
          <button class="sbtn" onclick="servoSet('arm',170)">Up</button>
        </div>
      </div>

    </div>
  </div>

  <!-- ── MACROS ── -->
  <div class="card">
    <div class="card-title">
      <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 2v20M2 12h20"/></svg>
      Macro Sequences
    </div>
    <div class="macro-grid">
      <button class="macro-btn" onclick="macroPick()">
        <span class="icon">📦</span>Pick Up
      </button>
      <button class="macro-btn" onclick="macroDrop()">
        <span class="icon">📤</span>Drop
      </button>
      <button class="macro-btn" onclick="macroHome()">
        <span class="icon">🏠</span>Home Pos
      </button>
      <button class="macro-btn" onclick="macroReady()">
        <span class="icon">⚡</span>Ready Pos
      </button>
    </div>
  </div>

</div><!-- /page -->

<script>
// ── WebSocket ──────────────────────────────────────────
var ws, reconnTimer;
var speed = 200;
var pressedKeys = new Set();

function connect() {
  ws = new WebSocket('ws://' + location.hostname + ':81/');
  ws.onopen = function() {
    document.getElementById('dot').className = 'dot ok';
    document.getElementById('statusTxt').textContent = 'Connected to ESP32 Robot';
    clearInterval(reconnTimer);
  };
  ws.onclose = function() {
    document.getElementById('dot').className = 'dot err';
    document.getElementById('statusTxt').textContent = 'Disconnected — retrying…';
    reconnTimer = setInterval(connect, 3000);
  };
  ws.onerror = function() {
    document.getElementById('statusTxt').textContent = 'Connection error';
  };
  ws.onmessage = function(e) { console.log('ESP32:', e.data); };
}

function send(motor, cmd, pwm) {
  if (!ws || ws.readyState !== 1) return;
  ws.send(JSON.stringify({ motor: motor, command: cmd, pwm: pwm !== undefined ? pwm : speed }));
}

// ── Drive ─────────────────────────────────────────────
var keyMap = { w:'forward', s:'backward', a:'left', d:'right' };
var btnMap  = { w:'btn-fwd', s:'btn-back', a:'btn-left', d:'btn-right' };
var kbdMap  = { w:'k-w', s:'k-s', a:'k-a', d:'k-d', ' ':'k-space' };

function kd(key) {
  if (pressedKeys.has(key)) return;
  pressedKeys.add(key);
  if (keyMap[key]) { send('robot', keyMap[key]); }
  var b = document.getElementById(btnMap[key]); if (b) b.classList.add('pressed');
  var k = document.getElementById(kbdMap[key]); if (k) k.classList.add('active');
}
function ku(key) {
  pressedKeys.delete(key);
  if (pressedKeys.size === 0) send('robot', 'stop');
  var b = document.getElementById(btnMap[key]); if (b) b.classList.remove('pressed');
  var k = document.getElementById(kbdMap[key]); if (k) k.classList.remove('active');
}

document.addEventListener('keydown', function(e) {
  var k = e.key === ' ' ? ' ' : e.key.toLowerCase();
  if (e.key === ' ') { e.preventDefault(); send('robot','stop'); kd(' '); return; }
  kd(k);
});
document.addEventListener('keyup', function(e) {
  var k = e.key === ' ' ? ' ' : e.key.toLowerCase();
  ku(k);
});

function speedChange(v) {
  speed = parseInt(v);
  document.getElementById('speedVal').textContent = v;
  document.getElementById('speedSlider').style.setProperty('--pct', ((v-60)/(255-60)*100)+'%');
}

// ── Servos ────────────────────────────────────────────
function servoMove(servo, val) {
  val = parseInt(val);
  if (servo === 'gripper') {
    document.getElementById('gAngleDisp').textContent = val;
    var pct = val/180*100;
    document.getElementById('gSlider').style.setProperty('--pct', pct+'%');
    rotateArm('gArm', val);
    send('servo', 'gripper', val);
  } else {
    document.getElementById('aAngleDisp').textContent = val;
    var pct = val/180*100;
    document.getElementById('aSlider').style.setProperty('--pct', pct+'%');
    rotateArm('aArm', val);
    send('servo', 'arm', val);
  }
}

function servoSet(servo, val) {
  var slider = servo === 'gripper' ? 'gSlider' : 'aSlider';
  document.getElementById(slider).value = val;
  servoMove(servo, val);
}

function rotateArm(id, angle) {
  var el = document.getElementById(id);
  if (!el) return;
  var rot = angle - 90;
  el.setAttribute('transform', 'rotate(' + rot + ', 22, 13)');
}

// ── Macros ────────────────────────────────────────────
function delay(ms) { return new Promise(r => setTimeout(r, ms)); }

async function macroPick() {
  servoSet('arm', 0);        await delay(600);
  servoSet('gripper', 90);   await delay(400);   // open jaws
  servoSet('arm', 0);        await delay(600);   // lower arm
  servoSet('gripper', 10);   await delay(500);   // close grip
  servoSet('arm', 120);      await delay(700);   // lift up
}

async function macroDrop() {
  servoSet('arm', 120);      await delay(400);
  servoSet('gripper', 90);   await delay(500);   // release
  await delay(300);
  servoSet('arm', 0);        await delay(600);   // lower
}

async function macroHome() {
  servoSet('gripper', 10);   await delay(400);
  servoSet('arm', 0);
}

async function macroReady() {
  servoSet('arm', 90);       await delay(500);
  servoSet('gripper', 90);
}

// ── Init ──────────────────────────────────────────────
window.onload = function() {
  connect();
  speedChange(200);
  rotateArm('gArm', 90);
  rotateArm('aArm', 0);
  document.body.setAttribute('tabindex','0');
  document.body.focus();
};
</script>
</body>
</html>
)=====";

// ══════════════════════════════════════════════════════
//  MOTOR CONTROL FUNCTIONS
// ══════════════════════════════════════════════════════
inline void motor1_fw(int s)    { analogWrite(LPWM1,0); analogWrite(RPWM1,s); }
inline void motor1_bw(int s)    { analogWrite(RPWM1,0); analogWrite(LPWM1,s); }
inline void motor1_stop()       { analogWrite(RPWM1,0); analogWrite(LPWM1,0); }

inline void motor2_fw(int s)    { analogWrite(LPWM2,0); analogWrite(RPWM2,s); }
inline void motor2_bw(int s)    { analogWrite(RPWM2,0); analogWrite(LPWM2,s); }
inline void motor2_stop()       { analogWrite(RPWM2,0); analogWrite(LPWM2,0); }

inline void move_forward(int s) { motor1_fw(s); motor2_fw(s); }
inline void move_backward(int s){ motor1_bw(s); motor2_bw(s); }
inline void left_turn(int s)    { motor1_fw(s); motor2_bw(s); }
inline void right_turn(int s)   { motor2_fw(s); motor1_bw(s); }
inline void stop_all()          { motor1_stop(); motor2_stop(); }

// ══════════════════════════════════════════════════════
//  HTTP + WebSocket HANDLERS
// ══════════════════════════════════════════════════════
void handleHttpRequest(WiFiClient client) {
  while (client.connected()) {
    if (!client.available()) continue;
    String line = client.readStringUntil('\n');
    if (line == "\r") break;
  }
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html");
  client.println("Connection: close");
  client.println();
  client.print(WEBPAGE);
  client.stop();
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {

    case WStype_DISCONNECTED:
      Serial.printf("[WS %u] Disconnected\n", num);
      stop_all();
      break;

    case WStype_CONNECTED:
      Serial.printf("[WS %u] Connected from %s\n", num,
                    webSocket.remoteIP(num).toString().c_str());
      webSocket.sendTXT(num, "{\"status\":\"ready\",\"msg\":\"ESP32 Robot Ready\"}");
      break;

    case WStype_TEXT: {
      StaticJsonDocument<128> doc;
      if (deserializeJson(doc, payload) != DeserializationError::Ok) {
        webSocket.sendTXT(num, "{\"error\":\"bad JSON\"}");
        return;
      }

      const char* motor   = doc["motor"];
      const char* command = doc["command"];
      int         pwm     = doc["pwm"] | 200;
      pwm = constrain(pwm, 0, 255);

      if (!motor || !command) {
        webSocket.sendTXT(num, "{\"error\":\"missing fields\"}");
        return;
      }

      // ── DC motor / drive commands ──────────────────
      bool isRobot = strcmp(motor, "robot") == 0;
      bool isServo = strcmp(motor, "servo") == 0;

      if (isRobot) {
        if      (strcmp(command,"forward")  == 0) { move_forward(pwm);  Serial.printf("FWD  speed=%d\n",pwm); }
        else if (strcmp(command,"backward") == 0) { move_backward(pwm); Serial.printf("BWD  speed=%d\n",pwm); }
        else if (strcmp(command,"left")     == 0) { left_turn(pwm);     Serial.printf("LEFT speed=%d\n",pwm); }
        else if (strcmp(command,"right")    == 0) { right_turn(pwm);    Serial.printf("RGHT speed=%d\n",pwm); }
        else if (strcmp(command,"stop")     == 0) { stop_all();         Serial.println("STOP"); }
      }

      // ── Servo commands ────────────────────────────
      // message format: { "motor":"servo", "command":"gripper"|"arm", "pwm":<angle> }
      else if (isServo) {
       int angle = pwm < 0 ? 0 : (pwm > 180 ? 180 : pwm);     // pwm field carries angle for servos

        if (strcmp(command, "gripper") == 0) {
          servoGripper.write(angle);
          gripperAngle = angle;
          Serial.printf("GRIPPER → %d°\n", angle);
        }
        else if (strcmp(command, "arm") == 0) {
          servoArm.write(angle);
          armAngle = angle;
          Serial.printf("ARM     → %d°\n", angle);
        }
      }

      // ── Echo confirmation ──────────────────────────
      char resp[120];
      snprintf(resp, sizeof(resp),
        "{\"motor\":\"%s\",\"command\":\"%s\",\"pwm\":%d,\"ok\":true}",
        motor, command, pwm);

      webSocket.sendTXT(num, resp);
      break;
    }

    default: break;
  }
}

// ══════════════════════════════════════════════════════
//  SETUP
// ══════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n╔══════════════════════════════════╗");
  Serial.println("║  ESP32 Pick & Drop Robot v1.0   ║");
  Serial.println("╚══════════════════════════════════╝");

  // Motor pins
  pinMode(RPWM1, OUTPUT); pinMode(LPWM1, OUTPUT);
  pinMode(RPWM2, OUTPUT); pinMode(LPWM2, OUTPUT);
  stop_all();
  Serial.println("✓ DC motors ready");

  // Servo attach
  servoGripper.attach(SERVO_GRIPPER_PIN, 500, 2400);
  servoArm.attach(SERVO_ARM_PIN, 500, 2400);
  servoGripper.write(GRIPPER_OPEN);
  servoArm.write(ARM_DOWN);
  Serial.println("✓ Servos attached (Gripper=GPIO18, Arm=GPIO19)");

  // WiFi AP
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
  if (WiFi.softAP(AP_SSID, AP_PASSWORD, 1, 0, 4)) {
    Serial.print("✓ AP started  SSID: ");
    Serial.println(AP_SSID);
    Serial.print("✓ URL: http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("✗ AP start failed!");
  }

  delay(500);
  if (MDNS.begin("esp32bot")) Serial.println("✓ mDNS: http://esp32bot.local");

  httpServer.begin();
  Serial.println("✓ HTTP  server → port 80");

  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
  Serial.println("✓ WebSocket server → port 81");

  Serial.println("\nReady! Connect to WiFi \"ESP32-Robot\" → http://192.168.4.1\n");
}

// ══════════════════════════════════════════════════════
//  LOOP
// ══════════════════════════════════════════════════════
void loop() {
  WiFiClient client = httpServer.available();
  if (client) handleHttpRequest(client);
  webSocket.loop();
}
