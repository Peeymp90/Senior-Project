/**！
 * @file sleep.ino
 * @brief This is an example of the C1001 mmWave Human Detection Sensor detecting the presence of people and their respiration and heart rates.
 * @copyright  Copyright (c) 2010 DFRobot Co.Ltd (http://www.dfrobot.com)
 * @license     The MIT License (MIT)
 * @author [tangjie](jie.tang@dfrobot.com)
 * @version  V1.0
 * @date  2024-06-03
 * @url https://github.com/DFRobot/DFRobot_HumanDetection
 */
#include "DFRobot_HumanDetection.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <PubSubClient.h>

const char *ssid = "Mw_Pun";
const char *password = "0623571477";

#define DEVICE_NAME "Bed1" // Change this to your device name

const char *mqtt_server = "172.28.102.192"; // IP ของ MQTT Broker 10.41.228.192
const int mqtt_port = 1883;

WiFiClient espClient;
PubSubClient client(espClient);

// InfluxDB v2.x settings
// const char* INFLUXDB_URL = "http://10.41.228.192:8086";
// const char* INFLUXDB_TOKEN = "YATlSUIte4A8ioqGIDhdi7UPqNbbdYfg6-R3lIEsOShlMRLYvhKE_w1CGj3eEW1SKucytEXX5mq4Pa-5EqM8Mg==";
// const char* INFLUXDB_ORG = "91e79a3c5a09bfbe";
// const char* INFLUXDB_BUCKET = "sensor_data";

DFRobot_HumanDetection hu(&Serial1);

void reconnect()
{
  while (!client.connected())
  {
    Serial.print("Connecting to MQTT...");
    if (client.connect("ESP32Client"))
    {
      Serial.println("connected");
    }
    else
    {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      delay(2000);
    }
  }
}

void setup()
{
  Serial.begin(115200);
  Serial1.begin(115200, SERIAL_8N1, 16, 17); // RX2 TX2

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected!");

  client.setServer(mqtt_server, mqtt_port);

  Serial.println("Start initialization");
  while (hu.begin() != 0)
  {
    Serial.println("init error!!!");
    delay(1000);
  }
  Serial.println("Initialization successful");

  Serial.println("Start switching work mode");
  while (hu.configWorkMode(hu.eSleepMode) != 0)
  {
    Serial.println("error!!!");
    delay(1000);
  }
  Serial.println("Work mode switch successful");

  Serial.print("Current work mode:");
  switch (hu.getWorkMode())
  {
  case 1:
    Serial.println("Fall detection mode");
    break;
  case 2:
    Serial.println("Sleep detection mode");
    break;
  default:
    Serial.println("Read error");
  }

  hu.configLEDLight(hu.eHPLed, 1); // Set HP LED switch, it will not light up even if the sensor detects a person when set to 0.
  hu.sensorRet();                  // Module reset, must perform sensorRet after setting data, otherwise the sensor may not be usable

  Serial.print("HP LED status:");
  switch (hu.getLEDLightState(hu.eHPLed))
  {
  case 0:
    Serial.println("Off");
    break;
  case 1:
    Serial.println("On");
    break;
  default:
    Serial.println("Read error");
  }

  Serial.println();
  Serial.println();
}

void loop()
{
  Serial.print("Existing information:");
  switch (hu.smHumanData(hu.eHumanPresence))
  {
  case 0:
    Serial.println("No one is present");
    break;
  case 1:
    Serial.println("Someone is present");
    break;
  default:
    Serial.println("Read error");
  }

  Serial.print("Motion information:");
  switch (hu.smHumanData(hu.eHumanMovement))
  {
  case 0:
    Serial.println("None");
    break;
  case 1:
    Serial.println("Still");
    break;
  case 2:
    Serial.println("Active");
    break;
  default:
    Serial.println("Read error");
  }

  Serial.printf("Body movement parameters:%d\n", hu.smHumanData(hu.eHumanMovingRange));
  Serial.printf("Respiration rate:%d\n", hu.getBreatheValue());
  Serial.printf("Heart rate:%d\n", hu.gitHeartRate());
  Serial.print("Bed entry status:");
  
  switch (hu.smSleepData(hu.eInOrNotInBed))
  {
  case 0:
    Serial.println("Out of bed");
    break;
  case 1:
    Serial.println("In bed");
    break;
  default:
    Serial.println("Read error");
  }
  Serial.print("Sleep status:");
  switch (hu.smSleepData(hu.eSleepState))
  {
  case 0:
    Serial.println("Deep sleep");
    break;
  case 1:
    Serial.println("Light sleep");
    break;
  case 2:
    Serial.println("Awake");
    break;
  case 3:
    Serial.println("None");
    break;
  default:
    Serial.println("Read error");
  }

  sendDataToMQTT();
  Serial.println();

  delay(100);
}

void sendDataToMQTT()
{
  if (!client.connected())
    reconnect();
  client.loop();

  int movement = hu.smHumanData(hu.eHumanMovingRange);
  int respiration = hu.getBreatheValue();
  int heartrate = hu.gitHeartRate();
  int bed = hu.smSleepData(hu.eInOrNotInBed);
  int sleep = hu.smSleepData(hu.eSleepState);

  String payload = "{\"movement\":" + String(movement) +
                   ",\"respiration\":" + String(respiration) +
                   ",\"heartrate\":" + String(heartrate) +
                   ",\"bedstatus\":" + String(bed) +
                   ",\"sleepstatus\":" + String(sleep) + "}";

  String topic = "sensors/room1/mmwave/" + String(DEVICE_NAME);
  client.publish(topic.c_str(), payload.c_str(), true);
  Serial.println("Published: " + payload);
}

// void sendDataToInfluxDB(){
//   if (WiFi.status() == WL_CONNECTED) {
//     HTTPClient http;

//     int movement = hu.smHumanData(hu.eHumanMovingRange);
//     int respiration = hu.getBreatheValue();
//     int heartrate = hu.gitHeartRate();

//     // InfluxDB line protocol (measurement,tag field1=value1,field2=value2,...)
//     String line = "mmwave_sensor,location=bedroom,device=esp32_01"
//                   " bodymovement=" + String(movement) +
//                   ",respiration=" + String(respiration) +
//                   ",heartrate=" + String(heartrate);
//     // เขียนไปยัง InfluxDB v2.x ผ่าน Write API
//     String url = String(INFLUXDB_URL) + "/api/v2/write?org=" + INFLUXDB_ORG + "&bucket=" + INFLUXDB_BUCKET + "&precision=s";

//     http.begin(url);
//     http.addHeader("Content-Type", "text/plain");
//     http.addHeader("Authorization", "Token " + String(INFLUXDB_TOKEN));

//     int httpCode = http.POST(line);
//     if (httpCode > 0) {
//       Serial.printf("InfluxDB Response: %d\n", httpCode);
//       Serial.println("Data sent: " + line);
//     } else {
//       Serial.printf("Error: %s\n", http.errorToString(httpCode).c_str());
//     }
//     http.end();
//   }
// }

// void sendDataToWeb() {
//   if (WiFi.status() == WL_CONNECTED) {
//     HTTPClient http;
//     String server = "https://192.168.1.159:5000/api/data";

//     // ตัวอย่างข้อมูลที่จะส่ง
//     String json = "{\"bedstatus\":"+ String(hu.smSleepData(hu.eInOrNotInBed)) +", \"sleepstatus\":" + String(hu.smSleepData(hu.eSleepState))+ "}";

//     http.begin(server);
//     http.addHeader("Content-Type", "application/json");

//     int httpResponseCode = http.POST(json);
//     Serial.println(httpResponseCode);

//     http.end();
//   }
// }
