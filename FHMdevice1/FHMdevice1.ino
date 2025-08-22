#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

#include <Preferences.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <MAX30105.h>
#include "filters.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#define BLYNK_TEMPLATE_NAME "Pulse Oximeter with Esp32"
#define BLYNK_AUTH_TOKEN "qb4snEp5TXYLvbOKNt_VtXh8TPwyHlKq"
const char* ssid = "realme P1 5G";
const char* password = "lavdeep123";
WebServer server(80);

int kickCountVal = 0;
float tempVal = 0;
float spo2Val = 0;
int bpmVal = 0;
String environmentStatus = "Safe";
String alertMessage = "No alerts";
// ----------- Shared Setup -----------

const char MAIN_page[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>Fetal Monitor Dashboard</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body {
      font-family: "Segoe UI", sans-serif;
      background-color: #f4f4f4;
      color: #333;
      margin: 0;
      padding: 1rem;
    }
    h1 {
      text-align: center;
      margin-bottom: 1rem;
    }
    .card {
      background: white;
      padding: 1rem;
      margin: 0.5rem auto;
      border-radius: 10px;
      max-width: 400px;
      box-shadow: 0 4px 6px rgba(0,0,0,0.1);
    }
    .alert {
      padding: 0.5rem;
      border-radius: 5px;
      margin-top: 0.5rem;
    }
    .ok { background: #d4edda; color: #155724; }
    .warn { background: #fff3cd; color: #856404; }
    .danger { background: #f8d7da; color: #721c24; }
    .label {
      font-weight: bold;
    }
  </style>
</head>
<body>
  <h1>Fetal Monitor</h1>

  <div class="card">
    <div class="label">Kick Count:</div>
    <div id="kickCount">--</div>
  </div>

  <div class="card">
    <div class="label">Temperature (°C):</div>
    <div id="temperature">--</div>
  </div>

  <div class="card">
    <div class="label">SpO2 (%):</div>
    <div id="spo2">--</div>
  </div>

  <div class="card">
    <div class="label">Heart Rate (BPM):</div>
    <div id="heartRate">--</div>
  </div>

  <div class="card">
    <div class="label">Environment:</div>
    <div id="environment">--</div>
  </div>

  <div class="card">
    <div class="label">Alerts:</div>
    <div id="alerts" class="alert ok">No alerts</div>
  </div>

  <script>
    setInterval(() => {
      fetch("/data")
        .then(res => res.json())
        .then(data => {
          document.getElementById("kickCount").textContent = data.kick;
          document.getElementById("temperature").textContent = data.temp.toFixed(2);
          document.getElementById("spo2").textContent = data.spo2.toFixed(1);
          document.getElementById("heartRate").textContent = data.bpm;
          document.getElementById("environment").textContent = data.env;

          const alerts = document.getElementById("alerts");
          alerts.textContent = data.alert;
          if (data.alert === "No alerts") {
            alerts.className = "alert ok";
          } else if (data.alert.includes("Warning")) {
            alerts.className = "alert warn";
          } else {
            alerts.className = "alert danger";
          }
        });
    }, 1000);
  </script>
</body>
</html>

)rawliteral";

void handleRoot() {
  server.send_P(200, "text/html", MAIN_page);
}

void setup() {
  Serial.begin(115200);
  while (!Serial) delay(10);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("WiFi connected");
  Serial.println(WiFi.localIP());
  Wire.begin();
  delay(100);

  // if(!setupFSR() || !setupMQ2() || !setupMPU() || !setupSpO2()) {
  // Serial.println("Initialization failed!");
  // while(1);
  // }
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.begin();

  setupFSR();
  setupMQ2();
  setupMPU();
  setupSpO2();
}

void loop() {
  server.handleClient();
  readFSR();
  readMQ2();
  readMPU();
  readSpO2();
  delay(500);  // General delay between cycles
}

// ========== FSR MODULE ==========

Preferences preferences;
#define FSR_PIN 34  // Analog pin connected to FSR

// Configuration
const int KICK_THRESHOLD = 20;            // Sensitive threshold for small fetal kicks
const unsigned long DEBOUNCE_TIME = 500;  // Ignore rapid triggers (ms)
const unsigned long MONITOR_DURATION = 2UL * 60 * 60 * 1000; // 2 hours in ms
const int KICK_MIN_LIMIT = 10;
const int KICK_MAX_LIMIT = 40;  // Optional upper limit for abnormal activity

// Kick Tracking
int kickCount = 0;
bool kickDetected = false;
unsigned long lastKickTime = 0;
unsigned long startTime;

void setupFSR() {
  preferences.end();
  pinMode(FSR_PIN, INPUT);
  startTime = millis();

  Serial.println("👶 Fetal Kick Monitor Started");
  Serial.println("Monitoring kicks for 2 hours...");
}

void readFSR() {
  int fsrValue = analogRead(FSR_PIN);

  detectKick(fsrValue);

  unsigned long currentTime = millis();
  if (currentTime - startTime >= MONITOR_DURATION) {
    checkKickHealth();
    resetKickCount();  // Restart monitoring
  }

  delay(10); // Short delay for signal stability
}

void detectKick(int fsrReading) {
  if (fsrReading > KICK_THRESHOLD) {
    if (!kickDetected && (millis() - lastKickTime > DEBOUNCE_TIME)) {
      kickCount++;
      lastKickTime = millis();
      kickDetected = true;
      Serial.print("🦶 Kick Detected! Count: ");
      Serial.println(kickCount);
    }
  } else {
    // Reset kickDetected when pressure drops
    if (kickDetected && (millis() - lastKickTime > DEBOUNCE_TIME / 2)) {
      kickDetected = false;
    }
  }
  kickCountVal = kickCount;
}

void checkKickHealth() {
  Serial.println("\n🕒 2-Hour Summary:");
  Serial.print("Total Kicks: ");
  Serial.println(kickCount);

  if (kickCount < KICK_MIN_LIMIT || kickCount > KICK_MAX_LIMIT) {
    Serial.println("⚠️ ALERT: Baby might be fatigued or overly active.");
    Serial.println("🩺 Please consult a doctor.");
    alertMessage = "⚠️ ALERT: Baby activity abnormal";
  } else {
    Serial.println("✅ Baby activity appears normal.");
    alertMessage = "No alerts";  // ✅ Reset when normal
  }
  Serial.println("Monitoring restarted.\n");
}

void resetKickCount() {
  kickCount = 0;
  lastKickTime = 0;
  startTime = millis();
}


// ========== MQ-2 MODULE ==========

#define MQ2_PIN 35         // Analog pin connected to MQ-2
#define WARMUP_TIME 1000  // 30 seconds initial warmup

// Gas concentration thresholds (adjust based on calibration)
const int SAFE_THRESHOLD = 800;    // Below this = Safe
const int MODERATE_THRESHOLD = 1000; // Below this = Moderate
// Anything above MODERATE = High Risk

// Smoothing parameters
const int NUM_READINGS = 10;
int readings[NUM_READINGS];
int readIndex = 0;
int total = 0;

void setupMQ2() {

  pinMode(MQ2_PIN, INPUT);
  
  // Initialize smoothing array
  for (int i = 0; i < NUM_READINGS; i++) {
    readings[i] = 0;
  }
  
  Serial.println("Calibrating MQ-2 sensor...");
  delay(WARMUP_TIME); // Allow sensor to warm up
  Serial.println("System Ready!");
}

void readMQ2() {
  // Remove oldest reading
  total -= readings[readIndex];
  
  // Read from sensor
  readings[readIndex] = analogRead(MQ2_PIN);
  
  // Add new reading to total
  total += readings[readIndex];
  
  // Advance to next position
  readIndex = (readIndex + 1) % NUM_READINGS;

  // Calculate smoothed value
  int smoothedValue = total / NUM_READINGS;
  
  // Calculate percentage (relative to max expected value)
  float percentage = (smoothedValue / 4095.0) * 100; // Changed from 2000 // Max expected ~2000
  percentage = constrain(percentage, 0, 100); // Limit to 0-100%

  // Determine risk level
  String riskLevel = "High Risk";
  if (smoothedValue < SAFE_THRESHOLD) {
    riskLevel = "Safe";
  } else if (smoothedValue < MODERATE_THRESHOLD) {
    riskLevel = "Moderate";
  }

  environmentStatus = riskLevel;

  // Display results
  Serial.print("Gas Level: ");
  Serial.print(smoothedValue);
  Serial.print(" (");
  Serial.print(percentage, 1);
  Serial.print("%) - ");
  Serial.print(riskLevel);
  
  if (riskLevel == "High Risk") {
    Serial.println("! Ventilate area immediately !");
    alertMessage = "⚠️ Air quality danger!";
  } else if (riskLevel == "Moderate") {
    Serial.println(" - Improve ventilation");
  } else {
    Serial.println(" - Environment OK");
  }
}



// ========== MPU6050 MODULE ==========

#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>

Adafruit_MPU6050 mpu;

void setupMPU() {
  Serial.println("Adafruit MPU6050 test!");

  // Try to initialize!
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    while (1) {
      delay(10);
    }
  }
  Serial.println("MPU6050 Found!");

  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  Serial.print("Accelerometer range set to: ");
  switch (mpu.getAccelerometerRange()) {
  case MPU6050_RANGE_2_G:
    Serial.println("+-2G");
    break;
  case MPU6050_RANGE_4_G:
    Serial.println("+-4G");
    break;
  case MPU6050_RANGE_8_G:
    Serial.println("+-8G");
    break;
  case MPU6050_RANGE_16_G:
    Serial.println("+-16G");
    break;
  }
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  Serial.print("Gyro range set to: ");
  switch (mpu.getGyroRange()) {
  case MPU6050_RANGE_250_DEG:
    Serial.println("+- 250 deg/s");
    break;
  case MPU6050_RANGE_500_DEG:
    Serial.println("+- 500 deg/s");
    break;
  case MPU6050_RANGE_1000_DEG:
    Serial.println("+- 1000 deg/s");
    break;
  case MPU6050_RANGE_2000_DEG:
    Serial.println("+- 2000 deg/s");
    break;
  }

  mpu.setFilterBandwidth(MPU6050_BAND_5_HZ);
  Serial.print("Filter bandwidth set to: ");
  switch (mpu.getFilterBandwidth()) {
  case MPU6050_BAND_260_HZ:
    Serial.println("260 Hz");
    break;
  case MPU6050_BAND_184_HZ:
    Serial.println("184 Hz");
    break;
  case MPU6050_BAND_94_HZ:
    Serial.println("94 Hz");
    break;
  case MPU6050_BAND_44_HZ:
    Serial.println("44 Hz");
    break;
  case MPU6050_BAND_21_HZ:
    Serial.println("21 Hz");
    break;
  case MPU6050_BAND_10_HZ:
    Serial.println("10 Hz");
    break;
  case MPU6050_BAND_5_HZ:
    Serial.println("5 Hz");
    break;
  }

  Serial.println("");

}

void readMPU() {
  /* Get new sensor events with the readings */
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  tempVal = temp.temperature; // Add this after reading temperature

  /* Print out the values */
  Serial.print("Acceleration X: ");
  Serial.print(a.acceleration.x);
  Serial.print(", Y: ");
  Serial.print(a.acceleration.y);
  Serial.print(", Z: ");
  Serial.print(a.acceleration.z);
  Serial.println(" m/s^2");

  Serial.print("Rotation X: ");
  Serial.print(g.gyro.x);
  Serial.print(", Y: ");
  Serial.print(g.gyro.y);
  Serial.print(", Z: ");
  Serial.print(g.gyro.z);
  Serial.println(" rad/s");

  Serial.print("Temperature: ");
  Serial.print(temp.temperature);
  Serial.println(" degC");

  Serial.println("");
}

// ========== SpO2 MODULE ==========

#include "filters.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>


#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64 
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
// Sensor (adjust to your sensor type)
MAX30105 sensor;
const auto kSamplingRate = sensor.SAMPLING_RATE_400SPS;
const float kSamplingFrequency = 400.0;

// Finger Detection Threshold and Cooldown
const unsigned long kFingerThreshold = 1000;
const unsigned int kFingerCooldownMs = 500;

// Edge Detection Threshold (decrease for MAX30100)
const float kEdgeThreshold = -2000.0;

// Filters
const float kLowPassCutoff = 5.0;
const float kHighPassCutoff = 0.5;

// Averaging
const bool kEnableAveraging = false;
const int kAveragingSamples = 5;
const int kSampleThreshold = 5;

void setupSpO2() {
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    // Handle error
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Initializing...");
  display.display();

  if (sensor.begin() && sensor.setSamplingRate(kSamplingRate)) {
    Serial.println("Sensor initialized");
    display.setCursor(0, 10);
    display.println("Sensor OK");
    display.display();
  } else {
    Serial.println("Sensor not found");
    display.setCursor(0, 10);
    display.println("Sensor Error");
    display.display();
    while (true);
  }
}

// Filter Instances
LowPassFilter low_pass_filter_red(kLowPassCutoff, kSamplingFrequency);
LowPassFilter low_pass_filter_ir(kLowPassCutoff, kSamplingFrequency);
HighPassFilter high_pass_filter(kHighPassCutoff, kSamplingFrequency);
Differentiator differentiator(kSamplingFrequency);
MovingAverageFilter<kAveragingSamples> averager_bpm;
MovingAverageFilter<kAveragingSamples> averager_r;
MovingAverageFilter<kAveragingSamples> averager_spo2;

// Statistic for pulse oximetry
MinMaxAvgStatistic stat_red;
MinMaxAvgStatistic stat_ir;

// R value to SpO2 calibration factors
// See https://www.maximintegrated.com/en/design/technical-documents/app-notes/6/6845.html
float kSpO2_A = 1.5958422;
float kSpO2_B = -34.6596622;
float kSpO2_C = 112.6898759;

// Timestamp of the last heartbeat
long last_heartbeat = 0;

// Timestamp for finger detection
long finger_timestamp = 0;
bool finger_detected = false;

// Last diff to detect zero crossing
float last_diff = NAN;
bool crossed = false;
long crossed_time = 0;

void readSpO2() {
  
  auto sample = sensor.readSample(1000);
  float current_value_red = sample.red;
  float current_value_ir = sample.ir;
  
  // Detect Finger using raw sensor value
  if(sample.red > kFingerThreshold) {
    if(millis() - finger_timestamp > kFingerCooldownMs) {
      finger_detected = true;
    }
  }
  else {
    // Reset values if the finger is removed
    differentiator.reset();
    averager_bpm.reset();
    averager_r.reset();
    averager_spo2.reset();
    low_pass_filter_red.reset();
    low_pass_filter_ir.reset();
    high_pass_filter.reset();
    stat_red.reset();
    stat_ir.reset();
    
    finger_detected = false;
    finger_timestamp = millis();
  }

  if(finger_detected) {
    current_value_red = low_pass_filter_red.process(current_value_red);
    current_value_ir = low_pass_filter_ir.process(current_value_ir);

    // Statistics for pulse oximetry
    stat_red.process(current_value_red);
    stat_ir.process(current_value_ir);

    // Heart beat detection using value for red LED
    float current_value = high_pass_filter.process(current_value_red);
    float current_diff = differentiator.process(current_value);

    // Valid values?
    if(!isnan(current_diff) && !isnan(last_diff)) {
      
      // Detect Heartbeat - Zero-Crossing
      if(last_diff > 0 && current_diff < 0) {
        crossed = true;
        crossed_time = millis();
      }
      
      if(current_diff > 0) {
        crossed = false;
      }
  
      // Detect Heartbeat - Falling Edge Threshold
      if(crossed && current_diff < kEdgeThreshold) {
        if(last_heartbeat != 0 && crossed_time - last_heartbeat > 300) {
          // Show Results
          int bpm = 60000/(crossed_time - last_heartbeat);
          
          float rred = (stat_red.maximum()-stat_red.minimum())/stat_red.average();
          float rir = (stat_ir.maximum()-stat_ir.minimum())/stat_ir.average();
          float r = rred/rir;
          float spo2 = kSpO2_A * r * r + kSpO2_B * r + kSpO2_C;

          bpmVal = bpm;
          spo2Val = spo2;
          if(spo2Val < 90 || bpmVal < 60 || bpmVal > 160) {
            alertMessage = "⚠️ Abnormal vital signs!";
          } else {
            alertMessage = "No alerts";  // Reset if normal
          }
          if(bpm > 50 && bpm < 250) {
            // Average?
            if(kEnableAveraging) {
              int average_bpm = averager_bpm.process(bpm);
              int average_r = averager_r.process(r);
              int average_spo2 = averager_spo2.process(spo2);
  
              // Show if enough samples have been collected
              if(averager_bpm.count() >= kSampleThreshold) {
                Serial.print("Time (ms): ");
                Serial.println(millis()); 
                Serial.print("Heart Rate (avg, bpm): ");
                Serial.println(average_bpm);
                Serial.print("R-Value (avg): ");
                Serial.println(average_r);  
                Serial.print("SpO2 (avg, %): ");
                Serial.println(average_spo2);  
              }
            }
            else {
              Serial.print("Time (ms): ");
              Serial.println(millis()); 
              Serial.print("Heart Rate (current, bpm): ");
              Serial.println(bpm);  
              Serial.print("R-Value (current): ");
              Serial.println(r);
              Serial.print("SpO2 (current, %): ");
              Serial.println(spo2); 
              display.clearDisplay();
              display.setTextSize(1);
              display.setCursor(0, 0);
              display.print("BPM: ");
              display.println(bpm);
              display.print("SpO2: ");
              display.print(spo2);
              display.println("%");
              display.display();
            }
          }

          // Reset statistic
          stat_red.reset();
          stat_ir.reset();
        }
  
        crossed = false;
        last_heartbeat = crossed_time;
      }
    }

    last_diff = current_diff;
  }
}
void handleData() {
  StaticJsonDocument<512> doc;
  doc["kick"] = kickCountVal;
  doc["temp"] = tempVal;
  doc["spo2"] = spo2Val;
  doc["bpm"] = bpmVal;
  doc["env"] = environmentStatus;
  doc["alert"] = alertMessage;

  String output;
  serializeJson(doc, output);
  server.send(200, "application/json", output);
}
