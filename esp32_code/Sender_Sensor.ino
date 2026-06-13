#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ===== CONFIG =====
const char* ssid = "Mw_Pun";
const char* password = "0623571477";
const char* mqtt_server = "172.28.102.192";  // Broker IP 10.41.228.192
const int mqtt_port = 1883;

// ===== Pin Setup =====
#define RED_PIN   32
#define GREEN_PIN 19
#define BLUE_PIN  33
#define BUZZER_PIN 23

WiFiClient espClient;
PubSubClient client(espClient);


void setColor(int r, int g, int b) {
  digitalWrite(RED_PIN, r);
  digitalWrite(GREEN_PIN, g);
  digitalWrite(BLUE_PIN, b);
}

void buzzerOn(bool on) {
  int out = on ? LOW : HIGH;  // active LOW
  digitalWrite(BUZZER_PIN, out);
  int state = digitalRead(BUZZER_PIN);
  Serial.printf("🔔 buzzerOn(%s) -> BUZZER_PIN=%d (written %d, read %d)\n", on ? "true" : "false", BUZZER_PIN, out, state);
}

// ===== Alert State Management (Non-blocking) =====
enum AlertState { ALERT_IDLE, ALERT_WARNING_BUZZ, ALERT_WARNING_PAUSE, ALERT_DANGER_BUZZ, ALERT_DANGER_PAUSE };
AlertState currentAlertState = ALERT_IDLE;
unsigned long alertTimer = 0;
int currentAlertLevel = 0;

void updateAlertSystem() {
  unsigned long currentTime = millis();

  switch (currentAlertState) {
    case ALERT_IDLE:
      // ไม่มีการแจ้งเตือน
      break;

    case ALERT_WARNING_BUZZ:
      if (currentTime - alertTimer >= 500) {
        buzzerOn(false);
        alertTimer = currentTime;
        currentAlertState = ALERT_WARNING_PAUSE;
      }
      break;

    case ALERT_WARNING_PAUSE:
      if (currentTime - alertTimer >= 2000) {
        buzzerOn(true);
        alertTimer = currentTime;
        currentAlertState = ALERT_WARNING_BUZZ;
      }
      break;

    case ALERT_DANGER_BUZZ:
      if (currentTime - alertTimer >= 1000) {
        buzzerOn(false);
        alertTimer = currentTime;
        currentAlertState = ALERT_DANGER_PAUSE;
      }
      break;

    case ALERT_DANGER_PAUSE:
      if (currentTime - alertTimer >= 1000) {
        buzzerOn(true);
        alertTimer = currentTime;
        currentAlertState = ALERT_DANGER_BUZZ;
      }
      break;
  }
}

void processAlert(int alertLevel, int bedstatus, int heartrate, int respiration) {
  currentAlertLevel = alertLevel;

  switch (alertLevel) {
    case 0:  // ปกติ
      setColor(1, 0, 1);  // เขียว
      currentAlertState = ALERT_IDLE;
      buzzerOn(false);
      Serial.println("✅ Status: Normal");
      break;

    case 1:  // คอยระวัง
      setColor(0, 0, 1);  // เหลือง
      if (currentAlertState == ALERT_IDLE) {
        currentAlertState = ALERT_WARNING_BUZZ;
        alertTimer = millis();
        buzzerOn(true);
      }
      Serial.println("⚠️ Status: Warning");
      break;

    case 2:  // อันตราย
      setColor(0, 1, 1);  // แดง
      if (currentAlertState != ALERT_DANGER_BUZZ && currentAlertState != ALERT_DANGER_PAUSE) {
        currentAlertState = ALERT_DANGER_BUZZ;
        alertTimer = millis();
        buzzerOn(true);
      }
      Serial.println("🚨 Status: Danger");
      break;

    default:
      setColor(1, 1, 1);  // ขาว (unknown)
      currentAlertState = ALERT_IDLE;
      buzzerOn(false);
      Serial.println("❓ Status: Unknown");
      break;
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  Serial.print("📩 Message arrived [");
  Serial.print(topic);
  Serial.print("] ");

  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  Serial.println(message);

  // ตรวจสอบว่าเป็น alert message หรือ sensor data
  String topicStr = String(topic);
  if (topicStr.startsWith("alerts/")) {
    // จัดการ alert message
    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, message);

    if (!error) {
      int alertLevel = doc["alertLevel"];
      int heartrate = doc["heartrate"];
      int respiration = doc["respiration"];
      int bedstatus = doc["bedstatus"];

      Serial.printf("🚨 ALERT - Level: %d | Bed: %d | HR: %d | RR: %d\n", alertLevel, bedstatus, heartrate, respiration);
      processAlert(alertLevel, bedstatus, heartrate, respiration);
    } else {
      Serial.println("❌ JSON parse error for alert");
    }
  } else {
    // จัดการ sensor data ตามปกติ (แสดง log เฉยๆ ไม่ต้อง process)
    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, message);

    if (!error) {
      int bedstatus = doc["bedstatus"];
      int heartrate = doc["heartrate"];
      int respiration = doc["respiration"];

      Serial.printf("📊 SENSOR - Bed: %d | HR: %d | RR: %d\n", bedstatus, heartrate, respiration);
      // ไม่เรียก processSensorData อีกต่อไป เพราะใช้ alert จาก server
    } else {
      Serial.println("❌ JSON parse error for sensor data");
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");
    if (client.connect("ESP32_BedMonitor")) {
      Serial.println("connected ✅");

      // Subscribe sensor data topic
      client.subscribe("sensors/room1/mmwave/Bed1");

      // Subscribe alert topic
      client.subscribe("alerts/room1/Bed1");

      Serial.println("📡 Subscribed to sensor data and alert topics");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" retrying in 5 seconds...");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(BUZZER_PIN, HIGH);  // ปิด buzzer เริ่มต้น (active LOW)

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected ✅");

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  // อัปเดตระบบ alert แบบ non-blocking
  updateAlertSystem();
}
