/*
 * ╔══════════════════════════════════════════════════════╗
 * ║   ESP32 Pick & Drop Robot Controller                 ║
 * ║   Motors (2x DC via BTS7960) + Servos (360° Cont.)   ║
 * ╚══════════════════════════════════════════════════════╝
 */

#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>

// ─── PIN DEFINITIONS (Core 3.x Safe Pins) ─────────────
#define RPWM1  18 // Right Motor Forward
#define LPWM1 19 // Right Motor Backward
#define dir  33  // Left Motor Forward
#define PWM  32  // Left Motor Backward

// Note: Moved off 34/35 as they are INPUT ONLY pins
#define SERVO_GRIPPER_PIN  21 
#define SERVO_ARM_PIN      26  
#define SERVO_ARM2_PIN    25 // <-- ADDED: Second arm servo pin

// ─── GLOBALS ──────────────────────────────────────────
WebServer server(80);
WebSocketsServer webSocket(81);

Servo servoGripper;
Servo servoArm;
Servo servoArm2; // <-- ADDED: Second arm servo object

// ══════════════════════════════════════════════════════
//  EMBEDDED HTML/CSS/JS  (served at http://192.168.4.1)
// ══════════════════════════════════════════════════════
const char WEBPAGE[] PROGMEM = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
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

/* ── D-pad ── */
.dpad{display:grid;grid-template-columns:repeat(3,72px);grid-template-rows:repeat(3,72px);
      gap:6px;justify-content:center;margin:0 auto}
.dpad-btn{background:var(--bg);border:1px solid var(--border);border-radius:10px;
  color:var(--text);font-size:22px;cursor:pointer;
  display:flex;align-items:center;justify-content:center;
  transition:all .12s;user-select:none;touch-action:manipulation}
.dpad-btn:active,.dpad-btn.pressed{background:rgba(0,229,255,0.1);border-color:var(--accent);
  color:var(--accent);transform:scale(.93);box-shadow:0 0 16px var(--glow)}
.dpad-stop{background:rgba(255,23,68,0.1);border-color:rgba(255,23,68,0.4);color:var(--red)}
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

/* ── FlySky Servos ── */
.servo-grid{display:flex;justify-content:space-around;align-items:center;gap:12px;margin-top:20px;}
.servo-block{display:flex;flex-direction:column;align-items:center;}
.servo-name{font-family:'Share Tech Mono',monospace;font-size:12px;letter-spacing:.15em;
            color:var(--dim);margin-bottom:15px;text-transform:uppercase}
.flysky-slider {
    -webkit-appearance: slider-vertical;
    writing-mode: bt-lr;
    width: 50px;
    height: 180px;
    background: var(--border);
    border-radius: 12px;
    outline: none;
    margin-bottom: 10px;
}
.flysky-slider::-webkit-slider-thumb {
    -webkit-appearance: none;
    width: 60px;
    height: 30px;
    border-radius: 6px;
    background: var(--bg);
    border: 2px solid var(--accent2);
    cursor: pointer;
    box-shadow: 0 0 10px rgba(255,109,0,0.3);
}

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

  <div class="card">
    <div class="card-title">Drive Motors</div>
    <div class="dpad">
      <div class="dpad-empty"></div>
      <button class="dpad-btn" id="btn-fwd">▲</button>
      <div class="dpad-empty"></div>
      <button class="dpad-btn" id="btn-left">◀</button>
      <button class="dpad-btn dpad-stop" id="btn-stop">■</button>
      <button class="dpad-btn" id="btn-right">▶</button>
      <div class="dpad-empty"></div>
      <button class="dpad-btn" id="btn-back">▼</button>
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
    </div>
  </div>

  <div class="card">
    <div class="card-title">FlySky 360° Controls</div>
    <div class="servo-grid">
      <div class="servo-block">
        <div class="servo-name">Arm Lift</div>
        <input type="range" class="flysky-slider" min="0" max="100" value="50" id="armSlider">
      </div>
      <div class="servo-block">
        <div class="servo-name">Gripper Jaw</div>
        <input type="range" class="flysky-slider" min="0" max="100" value="50" id="gripperSlider">
      </div>
    </div>
  </div>

</div>

<script>
// ── WebSocket ──────────────────────────────────────────
var connection = new WebSocket('ws://' + location.hostname + ':81/', ['arduino']);
var currentSpeed = 200;

connection.onopen = function () {
    document.getElementById('dot').className = 'dot ok';
    document.getElementById('statusTxt').textContent = 'Connected to ESP32';
};
connection.onclose = function () {
    document.getElementById('dot').className = 'dot err';
    document.getElementById('statusTxt').textContent = 'Disconnected';
};
connection.onerror = function (error) { console.log('WebSocket Error ', error); };

function sendCommand(motor, cmd, pwm) {
    if (connection.readyState === WebSocket.OPEN) {
        var msg = { motor: motor, command: cmd, pwm: pwm };
        connection.send(JSON.stringify(msg));
    }
}

// ── DC Drive Logic ────────────────────────────────────
let driveState = "stop";
function drive(cmd) {
    if (driveState !== cmd) {
        driveState = cmd;
        sendCommand("robot", cmd, currentSpeed);
    }
}

function speedChange(v) {
    currentSpeed = parseInt(v);
    document.getElementById('speedVal').textContent = v;
    document.getElementById('speedSlider').style.setProperty('--pct', ((v-60)/(255-60)*100)+'%');
    // If currently driving, update speed immediately
    if (driveState !== "stop") {
        sendCommand("robot", driveState, currentSpeed);
    }
}

// Keyboard Integration
const keyMap = { 'w':'forward', 's':'backward', 'a':'left', 'd':'right', 'W':'forward', 'S':'backward', 'A':'left', 'D':'right' };
const kbdMap = { 'w':'k-w', 's':'k-s', 'a':'k-a', 'd':'k-d' };

document.addEventListener('keydown', (e) => {
    if(e.repeat) return;
    if(keyMap[e.key]) {
        drive(keyMap[e.key]);
        let k = document.getElementById(kbdMap[e.key.toLowerCase()]);
        if(k) k.classList.add('active');
    }
});
document.addEventListener('keyup', (e) => {
    if(keyMap[e.key]) {
        drive('stop');
        let k = document.getElementById(kbdMap[e.key.toLowerCase()]);
        if(k) k.classList.remove('active');
    }
});

// UI Buttons Integration
const bindBtn = (id, cmd) => {
    const btn = document.getElementById(id);
    btn.addEventListener('mousedown', () => { btn.classList.add('pressed'); drive(cmd); });
    btn.addEventListener('touchstart', (e) => { e.preventDefault(); btn.classList.add('pressed'); drive(cmd); });
    btn.addEventListener('mouseup', () => { btn.classList.remove('pressed'); drive('stop'); });
    btn.addEventListener('touchend', (e) => { e.preventDefault(); btn.classList.remove('pressed'); drive('stop'); });
};
bindBtn('btn-fwd', 'forward'); bindBtn('btn-back', 'backward');
bindBtn('btn-left', 'left'); bindBtn('btn-right', 'right'); 
document.getElementById('btn-stop').addEventListener('click', () => drive('stop'));


// ── 360° Servo Logic (FlySky) ──────────────────────────
function initFlySkySlider(sliderId, servoName) {
    const slider = document.getElementById(sliderId);
    let currentState = 90; 

    function updateState() {
        let val = parseInt(slider.value);
        let newState = 90; // Deadband (42 to 58)

        if (val > 58) newState = 120; // FWD
        else if (val < 42) newState = 60; // BWD

        if (newState !== currentState) {
            currentState = newState;
            sendCommand("servo", servoName, currentState);
        }
    }

    function releaseSlider() {
        slider.value = 50; 
        if (currentState !== 90) {
            currentState = 90;
            sendCommand("servo", servoName, 90);
        }
    }

    slider.addEventListener('input', updateState);
    slider.addEventListener('pointerup', releaseSlider);
    slider.addEventListener('pointercancel', releaseSlider);
    slider.addEventListener('touchend', releaseSlider);
}

initFlySkySlider('gripperSlider', 'gripper');
initFlySkySlider('armSlider', 'arm');

// Initial Setup
speedChange(200);
document.body.setAttribute('tabindex','0');
document.body.focus();
</script>
</body>
</html>
)=====";

// ══════════════════════════════════════════════════════
//  MOTOR CONTROL FUNCTIONS (analogWrite)
// ══════════════════════════════════════════════════════
inline void stopRobot() {
    analogWrite(RPWM1, 0); analogWrite(LPWM1, 0);
    analogWrite(PWM, 0); digitalWrite(dir, LOW);
}

inline void driveRobot(String cmd, int speed) {
    if (cmd == "stop") { stopRobot(); }
    else if (cmd == "forward") {
        analogWrite(RPWM1, speed); analogWrite(LPWM1, 0);
        analogWrite(PWM, speed); digitalWrite(dir, HIGH);
    }
    else if (cmd == "backward") {
        analogWrite(RPWM1, 0); analogWrite(LPWM1, speed);
        analogWrite(PWM, speed); digitalWrite(dir, LOW);
    }
    else if (cmd == "left") {
        analogWrite(RPWM1, speed); analogWrite(LPWM1, 0);
        analogWrite(PWM, speed); digitalWrite(dir, LOW);
    }
    else if (cmd == "right") {
        analogWrite(RPWM1, 0); analogWrite(LPWM1, speed);
        analogWrite(PWM, speed); digitalWrite(dir, HIGH);
    }
}

// ══════════════════════════════════════════════════════
//  WEBSOCKET EVENT HANDLER
// ══════════════════════════════════════════════════════
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
    switch(type) {
        case WStype_DISCONNECTED:
            Serial.printf("[%u] Disconnected! Stopping all motors.\n", num);
            stopRobot();
            servoGripper.write(90);
            servoArm.write(90);
            servoArm2.write(90); // <-- ADDED: Stop second arm
            break;
            
            
        case WStype_TEXT:
            StaticJsonDocument<256> doc;
            DeserializationError error = deserializeJson(doc, payload);
            if (error) { Serial.println("JSON Parse Error"); return; }

            String motorType = doc["motor"];
            String command = doc["command"];
            int pwmVal = doc["pwm"];

            if (motorType == "robot") {
                driveRobot(command, pwmVal);
            } 
            else if (motorType == "servo") {
                if (command == "gripper") {
                    servoGripper.write(pwmVal);
                } else if (command == "arm") {
                    servoArm.write(pwmVal);
                    // <-- ADDED: Inverse logic for the second servo
                    // E.g., if one goes 120 (forward), the other goes 60 (backward)
                    servoArm2.write(180 - pwmVal); 
                }
            }
            break;
    }
}

// ══════════════════════════════════════════════════════
//  SETUP & LOOP
// ══════════════════════════════════════════════════════
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n╔══════════════════════════════════╗");
    Serial.println("║  ESP32 Pick & Drop Robot v2.0    ║");
    Serial.println("╚══════════════════════════════════╝");

    // 1. Setup Servos FIRST to lock in hardware timers
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
    ESP32PWM::allocateTimer(2);
    ESP32PWM::allocateTimer(3);
    
    servoGripper.setPeriodHertz(50);
    servoArm.setPeriodHertz(50);
    servoArm2.setPeriodHertz(50); // <-- ADDED
    
    servoGripper.attach(SERVO_GRIPPER_PIN, 500, 2500);
    servoArm.attach(SERVO_ARM_PIN, 500, 2500);
    servoArm2.attach(SERVO_ARM2_PIN, 500, 2500); // <-- ADDED
    
    servoGripper.write(137);
    servoArm.write(90);
    servoArm2.write(90); // <-- ADDED
    Serial.println("✓ 360° Servos Attached");

    // 2. Initialize DC Motor Pins
    pinMode(RPWM1, OUTPUT); pinMode(LPWM1, OUTPUT);
    pinMode(PWM, OUTPUT); pinMode(dir, OUTPUT);
    stopRobot();
    Serial.println("✓ DC Motors Ready");

    // 3. Setup WiFi AP
    WiFi.softAP("ESP32_PickDrop", ""); 
    IPAddress IP = WiFi.softAPIP();
    Serial.print("✓ AP IP address: ");
    Serial.println(IP);

    // 4. Setup WebServer
    server.on("/", []() {
        server.send(200, "text/html", WEBPAGE);
    });
    server.begin();
    Serial.println("✓ HTTP Server Started");

    // 5. Setup WebSocket
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);
    Serial.println("✓ WebSocket Server Started");
}

void loop() {
    webSocket.loop();
    server.handleClient();
}