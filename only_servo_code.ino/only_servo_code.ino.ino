#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

const char* ssid = "ESP32_Servo";
const char* password = "";

WebServer server(80);

Servo myservo;
int servoPin = 21 ;
int angle = 90;
  
String webpage = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<title>ESP32 Servo Control</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
</head>

<body style="text-align:center;font-family:Arial;">
<h2>ESP32 Servo Controller</h2>

<input type="range" min="0" max="180" value="90" id="slider" 
oninput="updateServo(this.value)">

<p>Angle: <span id="angle">90</span></p>

<script>
function updateServo(val){
document.getElementById("angle").innerHTML = val;
fetch("/servo?angle=" + val);
}
</script>

</body>
</html>
)rawliteral";

void handleRoot() {
  server.send(200, "text/html", webpage);
}

void handleServo() {
  if (server.hasArg("angle")) {
    angle = server.arg("angle").toInt();
    myservo.write(angle);
  }
  server.send(200, "text/plain", "OK");
}

void setup() {
  Serial.begin(115200);

  myservo.attach(servoPin);

  WiFi.softAP(ssid, password);

  Serial.println("AP Started");
  Serial.print("IP address: ");
  Serial.println(WiFi.softAPIP());

  server.on("/", handleRoot);
  server.on("/servo", handleServo); 

  server.begin();
}

void loop() {
  server.handleClient();
}

///Min-75
///Max-137