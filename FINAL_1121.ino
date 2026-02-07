#include <Wire.h>
#include <MPU6050.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>  // DHT library

// DHT11 Configuration - ONLY FOR TEMPERATURE
#define DHTPIN 14     // GPIO 14 for DHT11
#define DHTTYPE DHT11 // DHT 11

DHT dht(DHTPIN, DHTTYPE);

// Sensor object
MPU6050 mpu(0x68);

#define I2C_SDA 21
#define I2C_SCL 22

// WiFi
const char* ssid = "Jan's A54";
const char* password = "Gngoon123";

// MQTT
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;

WiFiClient espClient;
PubSubClient client(espClient);

// Topics
const char* temp_topic = "Temprature";
const char* vib_topic = "vibration";
const char* alert_topic = "temperature_alert";

// Alert threshold
const float ALERT_THRESHOLD = 30.0;

struct SensorData {
  float temperature = 25.0;    // From DHT11 only
  float vibration = 0;         // From MPU6050
  float ax = 0, ay = 0, az = 0;
  bool mpu_connected = false;
  bool dht_connected = false;
  bool temperature_alert = false;
  uint8_t mpu_address = 0;
};

SensorData sensorData;
unsigned long lastPublishTime = 0;
const unsigned long PUBLISH_INTERVAL = 3000;

void setup() {
  Serial.begin(115200);
  delay(3000);
  
  Serial.println("\n🏭 SMART FACTORY - DHT11 (Temp) + MPU6050 (Vib)");
  Serial.println("==============================================");
  Serial.print("🚨 Temperature Alert Threshold: ");
  Serial.print(ALERT_THRESHOLD);
  Serial.println("°C");
  
  // Initialize DHT11 for temperature ONLY
  Serial.println("\n🌡️ Initializing DHT11 for Temperature...");
  dht.begin();
  delay(2000);
  
  // Test DHT11
  testDHT11();
  
  // Initialize I2C for MPU6050
  Wire.begin(I2C_SDA, I2C_SCL);
  delay(1000);
  
  // Find and initialize MPU6050
  findAndInitializeMPU();
  
  // Connect to WiFi
  connectWiFi();
  
  // Setup MQTT
  client.setServer(mqtt_server, mqtt_port);
  
  Serial.println("\n✅ SYSTEM READY");
  Serial.println("================================");
}

void loop() {
  if (!client.connected()) {
    connectMQTT();
  }
  client.loop();
  
  if (millis() - lastPublishTime >= PUBLISH_INTERVAL) {
    readSensors();
    checkTemperatureAlert();
    publishData();
    lastPublishTime = millis();
  }
  
  delay(50);
}

void testDHT11() {
  Serial.print("🔍 Testing DHT11... ");
  
  // Read temperature to test connection
  float testTemp = dht.readTemperature();
  
  if (isnan(testTemp)) {
    Serial.println("❌ NOT DETECTED");
    Serial.println("TROUBLESHOOTING:");
    Serial.println("1. Check DHT11 connections to GPIO 14");
    Serial.println("2. VCC -> 3.3V, GND -> GND");
    Serial.println("3. Add 10K resistor between VCC and DATA");
    sensorData.dht_connected = false;
  } else {
    Serial.println("✅ CONNECTED");
    sensorData.dht_connected = true;
  }
}

void checkTemperatureAlert() {
  bool previous_alert = sensorData.temperature_alert;
  
  // Set alert TRUE if DHT11 temperature > 30°C
  sensorData.temperature_alert = (sensorData.temperature > ALERT_THRESHOLD);
  
  // Log alert status change
  if (previous_alert != sensorData.temperature_alert) {
    if (sensorData.temperature_alert) {
      Serial.print("🚨 ALERT: Temperature > ");
      Serial.print(ALERT_THRESHOLD);
      Serial.println("°C!");
    } else {
      Serial.print("✅ ALERT CLEARED: Temperature ≤ ");
      Serial.print(ALERT_THRESHOLD);
      Serial.println("°C");
    }
  }
}

void findAndInitializeMPU() {
  Serial.println("\n🔍 Searching for MPU6050 for Vibration...");
  
  // Try address 0x68
  Serial.print("   Testing 0x68... ");
  Wire.beginTransmission(0x68);
  byte error1 = Wire.endTransmission();
  
  if(error1 == 0) {
    Serial.println("✅ FOUND");
    sensorData.mpu_address = 0x68;
  } else {
    Serial.println("❌ NOT FOUND");
  }
  
  // Try address 0x69
  Serial.print("   Testing 0x69... ");
  Wire.beginTransmission(0x69);
  byte error2 = Wire.endTransmission();
  
  if(error2 == 0) {
    Serial.println("✅ FOUND");
    sensorData.mpu_address = 0x69;
  } else {
    Serial.println("❌ NOT FOUND");
  }
  
  // Initialize with found address
  if(sensorData.mpu_address != 0) {
    Serial.print("\n🔧 Initializing at 0x");
    Serial.print(sensorData.mpu_address, HEX);
    Serial.println("...");
    
    mpu = MPU6050(sensorData.mpu_address);
    mpu.initialize();
    delay(500);
    
    if(mpu.testConnection()) {
      sensorData.mpu_connected = true;
      Serial.println("✅ CONNECTED");
      
      // Configure MPU6050 for vibration sensing
      mpu.setSleepEnabled(false);
      mpu.setFullScaleAccelRange(MPU6050_ACCEL_FS_2);
      mpu.setDLPFMode(MPU6050_DLPF_BW_98);
    } else {
      Serial.println("❌ FAILED TO INITIALIZE");
    }
  } else {
    Serial.println("\n❌ MPU6050 NOT DETECTED - Vibration will be simulated");
  }
}

void connectWiFi() {
  Serial.print("\n📶 WiFi...");
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while(WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if(WiFi.status() == WL_CONNECTED) {
    Serial.println("✅");
    Serial.print("   IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("❌");
  }
}

void connectMQTT() {
  Serial.print("🔗 MQTT...");
  String clientId = "Factory-DHT11-Temp-" + String(random(0xffff), HEX);
  
  if(client.connect(clientId.c_str())) {
    Serial.println("✅");
  } else {
    Serial.println("❌");
  }
}

void readSensors() {
  // READ TEMPERATURE FROM DHT11
  if(sensorData.dht_connected) {
    float temp = dht.readTemperature();  // Read Celsius
    
    if (!isnan(temp)) {
      sensorData.temperature = temp;
      Serial.print("📈 DHT11 Raw Temp: ");
      Serial.print(temp);
      Serial.println("°C");
    } else {
      Serial.println("⚠️ Failed to read DHT11 temperature");
      sensorData.temperature = 25.0;  // Default fallback
    }
  } else {
    // DHT11 simulation
    sensorData.temperature = 24.0 + (random(-8, 8) / 10.0);
  }
  
  // READ VIBRATION FROM MPU6050
  if(sensorData.mpu_connected) {
    // Read raw accelerometer data
    int16_t ax, ay, az, gx, gy, gz;
    mpu.getMotion6(&ax, &ay, &az, &gx, &gy, &gz);
    
    // Store raw values
    sensorData.ax = ax / 16384.0;
    sensorData.ay = ay / 16384.0;
    sensorData.az = az / 16384.0;
    
    // Calculate total acceleration magnitude
    float total_accel = sqrt(sensorData.ax*sensorData.ax + 
                            sensorData.ay*sensorData.ay + 
                            sensorData.az*sensorData.az);
    
    // Vibration = deviation from gravity (1g)
    sensorData.vibration = abs(total_accel - 1.0);
    
    // Apply threshold
    if(sensorData.vibration < 0.02) sensorData.vibration = 0;
  } else {
    // MPU6050 simulation
    sensorData.vibration = 0.03 + (random(0, 15) / 100.0);
  }
}

void publishData() {
  if(!client.connected()) return;
  
  char tempStr[10];
  char vibStr[10];
  
  dtostrf(sensorData.temperature, 4, 1, tempStr);
  dtostrf(sensorData.vibration, 4, 3, vibStr);
  
  // Publish DHT11 temperature
  bool tempSent = client.publish(temp_topic, tempStr);
  
  // Publish MPU6050 vibration
  bool vibSent = client.publish(vib_topic, vibStr);
  
  // Publish alert status
  char alertStr[2];
  alertStr[0] = sensorData.temperature_alert ? '1' : '0';
  alertStr[1] = '\0';
  bool alertSent = client.publish(alert_topic, alertStr);
  
  // Display data on Serial Monitor
  Serial.println("\n📤 SENSOR DATA:");
  Serial.println("================");
  
  Serial.print("🌡️  DHT11 Temperature: ");
  Serial.print(tempStr);
  Serial.print("°C ");
  if (sensorData.temperature_alert) {
    Serial.print("🚨 ALERT!");
  }
  Serial.println();
  
  Serial.print("📊 MPU6050 Vibration: ");
  Serial.print(vibStr);
  Serial.println(" g");
  
  Serial.print("🔴 Alert Status: ");
  Serial.println(sensorData.temperature_alert ? "TRUE" : "FALSE");
  
  // Display sensor status
  Serial.print("🔌 DHT11: ");
  Serial.println(sensorData.dht_connected ? "✅ CONNECTED" : "❌ DISCONNECTED");
  
  Serial.print("🔌 MPU6050: ");
  Serial.println(sensorData.mpu_connected ? "✅ CONNECTED" : "❌ DISCONNECTED");
  
  Serial.println("-------------------");
}