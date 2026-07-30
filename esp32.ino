#include <WiFi.h>
#include <WebServer.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <Arduino_JSON.h> // You may need to install this library from the Library Manager

// --- Wi-Fi Credentials ---
const char* ssid = "ESP32_BOT";
const char* pass = "ESP32_BOT";

// --- Pin Definitions ---
const int IR_ENTRY_PIN = 27;
const int IR_EXIT_PIN = 26;
const int MQ2_ANALOG_PIN = 34;
const int MQ2_DIGITAL_PIN = 32;
const int MANUAL_EMERGENCY_PIN = 15; // NEW: Pin for manual emergency trigger
const int BUZZER_PIN = 18;
const int SERVO_ENTRY_PIN = 12;
const int SERVO_EXIT_PIN = 13;

// --- Thresholds ---
const int CROWD_THRESHOLD = 6;

// --- Global Variables ---
volatile int peopleCount = 0;
int smokeAnalogValue = 0;
bool emergencyState = false;

// --- Object Declarations ---
WebServer server(80);
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo entryServo;
Servo exitServo;

// --- Function Prototypes ---
void handleRoot();
void handleData();
void handleControl();
void triggerEmergency();
void resetSystem();
void updateNormalDisplay();
String getHtmlPage();

void setup() {
  Serial.begin(115200);

  // --- Initialize Components ---
  pinMode(IR_ENTRY_PIN, INPUT_PULLUP);
  pinMode(IR_EXIT_PIN, INPUT_PULLUP);
  pinMode(MQ2_ANALOG_PIN, INPUT);
  pinMode(MQ2_DIGITAL_PIN, INPUT);
  pinMode(MANUAL_EMERGENCY_PIN, INPUT); // NEW: Set pin 15 as an input
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  entryServo.attach(SERVO_ENTRY_PIN);
  exitServo.attach(SERVO_EXIT_PIN);
  entryServo.write(0);
  exitServo.write(0);

  lcd.init();
  lcd.backlight();
  lcd.print("System Starting");

  // --- Connect to Wi-Fi ---
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("IP Address:");
  lcd.setCursor(0, 1);
  lcd.print(WiFi.localIP());
  delay(2000);

  // --- Web Server Routes ---
  server.on("/", HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.on("/control", HTTP_POST, handleControl);
  server.begin();
  
  lcd.clear();
  lcd.print("System Ready");
}

void loop() {
  server.handleClient();

  // --- Sensor Readings ---
  if (digitalRead(IR_ENTRY_PIN) == LOW) {
    peopleCount++;
    delay(500);
  }
  if (digitalRead(IR_EXIT_PIN) == LOW) {
    if (peopleCount > 0) {
      peopleCount--;
    }
    delay(500);
  }
  smokeAnalogValue = analogRead(MQ2_ANALOG_PIN);
  bool smokeDetected = (digitalRead(MQ2_DIGITAL_PIN) == LOW);
  bool manualEmergencyTriggered = (digitalRead(MANUAL_EMERGENCY_PIN) == HIGH); // NEW: Read state of pin 15

  // --- Emergency Logic ---
  // The OR condition now includes the manual trigger pin
  if (peopleCount > CROWD_THRESHOLD || smokeDetected || manualEmergencyTriggered) {
    if (!emergencyState) {
      triggerEmergency();
    }
  } else {
    if (emergencyState) {
      resetSystem();
    }
  }

  if (!emergencyState) {
    updateNormalDisplay();
  }
  delay(100);
}

void handleData() {
  JSONVar data;
  data["count"] = peopleCount;
  data["smoke"] = smokeAnalogValue;
  data["emergency"] = emergencyState;
  
  String jsonString = JSON.stringify(data);
  server.send(200, "application/json", jsonString);
}

void triggerEmergency() {
  emergencyState = true;
  digitalWrite(BUZZER_PIN, HIGH);
  delay(1000);
  digitalWrite(BUZZER_PIN, LOW);
  entryServo.write(0);
  exitServo.write(90);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("EMERGENCY!");
  lcd.setCursor(0, 1);
  lcd.print("Use Exit Gate ->");
}

void resetSystem() {
  emergencyState = false;
  digitalWrite(BUZZER_PIN, LOW);
  entryServo.write(0);
  exitServo.write(0);
}

void updateNormalDisplay() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Count: ");
  lcd.print(peopleCount);
  lcd.setCursor(0, 1);
  lcd.print("Smoke: ");
  lcd.print(smokeAnalogValue);
}

void handleRoot() {
  server.send(200, "text/html", getHtmlPage());
}

void handleControl() {
  if (server.hasArg("action")) {
    String action = server.arg("action");
    if (action == "open_entry") entryServo.write(90);
    else if (action == "close_entry") entryServo.write(0);
    else if (action == "open_exit") exitServo.write(90);
    else if (action == "close_exit") exitServo.write(0);
    else if (action == "emergency") triggerEmergency();
    else if (action == "reset") resetSystem();
  }
  server.sendHeader("Location", "/");
  server.send(303);
}

// --- HTML and JAVASCRIPT (No changes needed here) ---
String getHtmlPage() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <title>IoT Crowd Management</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <style>
        body { font-family: Arial, sans-serif; text-align: center; }
        .card { background-color: #f2f2f2; padding: 20px; margin: 10px auto; border-radius: 10px; max-width: 400px; }
        .btn { padding: 10px 20px; font-size: 16px; margin: 5px; border-radius: 5px; border: none; cursor: pointer; }
        .btn-green { background-color: #4CAF50; color: white; }
        .btn-red { background-color: #f44336; color: white; }
        .btn-gray { background-color: #e7e7e7; color: black; }
        #statusText.emergency { color: red; font-weight: bold; }
        #statusText.normal { color: green; }
    </style>
</head>
<body>
    <h1>Crowd Management System</h1>
    <div class='card'>
        <h2>Live Status</h2>
        <p><strong>Crowd Count:</strong> <span id='count'>--</span></p>
        <p><strong>Smoke Level (Analog):</strong> <span id='smoke'>--</span></p>
        <h3 id='statusText'>Connecting...</h3>
    </div>
    <div class='card'>
        <h2>Manual Controls</h2>
        <form action='/control' method='post'>
            <button class='btn btn-green' name='action' value='open_entry'>Open Entry</button>
            <button class='btn btn-red' name='action' value='close_entry'>Close Entry</button><br>
            <button class='btn btn-green' name='action' value='open_exit'>Open Exit</button>
            <button class='btn btn-red' name='action' value='close_exit'>Close Exit</button>
        </form>
    </div>
    <div class='card'>
        <h2>Emergency System</h2>
        <form action='/control' method='post'>
            <button class='btn btn-red' name='action' value='emergency'>TRIGGER ALARM</button>
            <button class='btn btn-gray' name='action' value='reset'>RESET SYSTEM</button>
        </form>
    </div>

    <script>
        let lastEmergencyState = false;

        function updateSensorData() {
            fetch('/data')
                .then(response => response.json())
                .then(data => {
                    document.getElementById('count').innerText = data.count;
                    document.getElementById('smoke').innerText = data.smoke;
                    
                    const statusElement = document.getElementById('statusText');
                    if (data.emergency) {
                        statusElement.innerText = 'EMERGENCY ACTIVE';
                        statusElement.className = 'emergency';
                        if (!lastEmergencyState) {
                            alert('EMERGENCY!!! Please vacant the place');
                        }
                    } else {
                        statusElement.innerText = 'SYSTEM NORMAL';
                        statusElement.className = 'normal';
                    }
                    lastEmergencyState = data.emergency;
                })
                .catch(error => console.error('Error fetching data:', error));
        }

        window.onload = updateSensorData;
        setInterval(updateSensorData, 2000); 
    </script>
</body>
</html>
)rawliteral";
  return html;
}
