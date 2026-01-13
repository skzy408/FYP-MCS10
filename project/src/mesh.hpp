#ifndef Communet_Setup_HPP
#define Communet_Setup_HPP

#if (ARDUINO >= 100)
  #include <Arduino.h>
#else
  #include <WProgram.h>
#endif

#include <painlessMesh.h>
#include <ArduinoJson.h>
#include <map>
#include <DHT.h>
#include <Firebase_ESP_Client.h>
#include <WiFi.h>
#include <time.h>

//-----------------------Hardware Definitions-----------------------
#define SENSOR_VOLTAGE  3.3f
#define DHT_PIN         32
#define MOISTURE_PIN    33

#define DHT_TYPE        DHT22
DHT dht(DHT_PIN, DHT_TYPE);

//-----------------------Moisture Calibrated Constants-----------------------
// Source:
// https://makersportal.com/blog/2020/5/26/capacitive-soil-moisture-calibration-with-arduino
#define MOISTURE_SLOPE      2.48f
#define MOISTURE_INTERCEPT  -0.72f

//-----------------------Time Server Definitions-----------------------
#define NTP_SERVER_1  "pool.ntp.org"
#define NTP_SERVER_2  "time.nist.gov"
#define TIME_ZONE   8

struct tm timeinfo;

//-----------------------Software Variables-----------------------
#define MAX_NODE 256
#define READING_AMOUNT 3
int nodeId[MAX_NODE];
float sensorData[MAX_NODE * READING_AMOUNT];
uint8_t dataCollectionCount = 0;

//-----------------------Enum Definitions-----------------------
typedef enum {
  AP,
  STA,
  AP_STA
} ModeTypes;

typedef enum {
  ROOT,
  MEMBER
} RoleTypes;

typedef enum {
  ROOT_PRESENT,
  NEW_NODE,
  MESSAGE,
  BROADCAST,
  DATA_COLLECTION,
  DATA_COLLECTION_RESPONSE
} ActionTypes;

painlessMesh mesh;

IPAddress STA_IP(0,0,0,0);
IPAddress AP_IP(0,0,0,0);

SimpleList<uint32_t> nodes;

RoleTypes NODE_ROLE_ARG;

uint32_t ROOT_ID;
uint16_t DNS_PORT = 53;

extern FirebaseData fbdo;
extern FirebaseAuth auth;
extern FirebaseConfig config;

//-----------------------Task Declarations-----------------------
Scheduler userScheduler;

void dataCollectionTaskCallback() {
  auto nodes = mesh.getNodeList();
  auto it = nodes.begin();

  Serial.printf("Clearing sensor data array\n");
  memset(nodeId, 0, sizeof(nodeId));
  memset(sensorData, 0, sizeof(sensorData));
  dataCollectionCount = 0;

  while (it != nodes.end() ) {
    String msg;
    JsonDocument jsonBuffer;
    JsonObject msgObj = jsonBuffer.to<JsonObject>();

    msgObj["ACTION"] = DATA_COLLECTION;
    msgObj["SENDER_ID"] = mesh.getNodeId();
    msgObj["RECEIVER_ID"] = *it;
    serializeJson(msgObj, msg);

    Serial.printf("Asking node %u for data\n", *it);
    mesh.sendSingle(*it, msg);

    it++;
  }
}
const unsigned long COLLECTION_INTERVAL = 30000;
Task dataCollectionTask(COLLECTION_INTERVAL, TASK_FOREVER, &dataCollectionTaskCallback);

//-----------------------sensorDataCollection-----------------------
void sensorDataCollection() {
  // DHT22 Readings
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  // Moisture Analog Readings & Conversion
  float analogValue = analogRead(MOISTURE_PIN);
  float moistureVoltage = (analogValue / 4095.0) * 3.3f;
  float volumetricWater = ((1 / moistureVoltage) * float(MOISTURE_SLOPE)) + float(MOISTURE_INTERCEPT);

  Serial.printf("Humidity: %f %\tTemperature: %f C\tWater Volume: %f ml/cm^3\n", h, t, volumetricWater);
  
  String msg;
  JsonDocument jsonBuffer;
  JsonObject root = jsonBuffer.to<JsonObject>();

  root["ACTION"] = DATA_COLLECTION_RESPONSE;
  root["SENDER_ID"] = mesh.getNodeId();
  root["RECEIVER_ID"] = ROOT_ID;
  root["HUMIDITY"] = h;
  root["TEMPERATURE"] = t;
  root["MOISTURE"] = volumetricWater;

  serializeJson(root, msg);

  Serial.printf("Sending data to %u\n", ROOT_ID);
  mesh.sendSingle(ROOT_ID, msg);
}

//-----------------------receivedCallback-----------------------
void receivedCallback( uint32_t from, String &snapshot ) {
  JsonDocument jsonBuffer;
  deserializeJson(jsonBuffer, snapshot);
  JsonObject msg = jsonBuffer.as<JsonObject>();

  uint8_t action = msg["ACTION"].as<uint8_t>();

  if(msg["RECEIVER_ID"] == mesh.getNodeId() || action == BROADCAST) {
    switch(action) {
      case ROOT_PRESENT:
        ROOT_ID = msg["ROOT_ID"].as<uint32_t>();
        if(mesh.isRoot() && mesh.getNodeId() != ROOT_ID) {
          mesh.setRoot(false);
        }
        Serial.printf("Communet: Mesh contains root of id[%u]\n", ROOT_ID);
        mesh.setContainsRoot(true);
        break;

      case NEW_NODE:
        break;

      case MESSAGE:
        Serial.printf("Communet: Received from %u msg= %s\n", 
          msg["SENDER_ID"].as<uint32_t>(), 
          msg["CONTENT"].as<String>().c_str()
        );
        break;

      case BROADCAST:
        Serial.printf("Communet: Received broadcast from %u msg= %s\n",
          msg["SENDER_ID"].as<uint32_t>(),
          msg["CONTENT"].as<String>().c_str()
        );
        break;

      case DATA_COLLECTION:
        Serial.printf("Communet: Received data collection from %u\n", 
          msg["SENDER_ID"].as<uint32_t>()
        );
        
        sensorDataCollection();
        break;

      case DATA_COLLECTION_RESPONSE:
        Serial.printf("Communet: Received data collection result from %u\n", 
          msg["SENDER_ID"].as<uint32_t>()
        );

        Serial.printf("Humidity: %f %\tTemperature: %f C\tWater Volume: %f ml/cm^3\n",
          msg["HUMIDITY"].as<float>(),
          msg["TEMPERATURE"].as<float>(),
          msg["MOISTURE"].as<float>()
        );

        Serial.printf("Added result from node %u to list\n", msg["SENDER_ID"].as<uint32_t>());
        nodeId[dataCollectionCount] = msg["SENDER_ID"].as<uint32_t>();
        sensorData[dataCollectionCount * READING_AMOUNT] = msg["HUMIDITY"].as<float>();
        sensorData[(dataCollectionCount * READING_AMOUNT) + 1] = msg["TEMPERATURE"].as<float>();
        sensorData[(dataCollectionCount * READING_AMOUNT) + 2] = msg["MOISTURE"].as<float>();
        dataCollectionCount++;

        // getLocalTime(&timeinfo);
        // Serial.printf("Timestamp: %s\n", asctime(&timeinfo));
        // const int MAX_ATTEMPTS = 30;
        // int retries = 0;
        // Serial.printf("Waiting for time");
        // while(!getLocalTime(&timeinfo) && retries < MAX_ATTEMPTS) {
        //   Serial.print(".");
        //   retries++;
        //   delay(1000);
        // }

        Serial.printf("Node Num: %u, Data Num: %u\n", mesh.getNodeList().size(), dataCollectionCount);
        if(mesh.isRoot() && dataCollectionCount == mesh.getNodeList().size()) {
          // Gets timestamp from ntp
          if(!getLocalTime(&timeinfo)){
            Serial.println("Failed to obtain time");
            return;
          }

          if(!Firebase.ready()) {
            Serial.println("Firebase not ready");
            return;
          }

          String timestamp = asctime(&timeinfo);

          for(int i = 0; i < dataCollectionCount; i++) {        
            FirebaseJson fbJson;
            fbJson.add("HUMIDITY", sensorData[i * READING_AMOUNT]);
            fbJson.add("TEMPERATURE", sensorData[(i * READING_AMOUNT) + 1]);
            fbJson.add("MOISTURE", sensorData[(i * READING_AMOUNT) + 2]);
            fbJson.add("TIMESTAMP", timestamp);

            String path = "/json/" + String(nodeId[i]);

            Serial.printf("Sending node %u data to firebase\n", nodeId[i]);
            if (Firebase.RTDB.pushJSON(&fbdo, path, &fbJson)) {
              Serial.println("Data sent successfully");
            } else {
              Serial.println("Failed to send data:");
              Serial.println(fbdo.errorReason());
            }
          }

          // FirebaseJson fbJson;
          // fbJson.add("HUMIDITY", msg["HUMIDITY"].as<float>());
          // fbJson.add("TEMPERATURE", msg["TEMPERATURE"].as<float>());
          // fbJson.add("MOISTURE", msg["MOISTURE"].as<float>());
          // fbJson.add("TIMESTAMP", asctime(&timeinfo));

          // String path = "/json/" + String(msg["SENDER_ID"].as<uint32_t>());

          // Serial.printf("Sending data to firebase\n");
          // if (Firebase.RTDB.pushJSON(&fbdo, path, &fbJson)) {
          //   Serial.println("Data sent successfully");
          // } else {
          //   Serial.println("Failed to send data:");
          //   Serial.println(fbdo.errorReason());
          // }
        } else {
          Serial.println("Data parity error");
        }
        break;

      default:
        break;
    }
  }
}

//-----------------------newConnectionCallback-----------------------
void newConnectionCallback(uint32_t nodeId) {
  Serial.printf("-->Communet: New Connection, nodeId= %u\n", nodeId);
  Serial.printf("-->Communet: New Connection, %s\n", mesh.subConnectionJson(true).c_str());
  // Send root info to new node (Only works on root node)
  if(ROOT_ID > 0) {
    String msg;
    JsonDocument jsonBuffer;
    JsonObject root = jsonBuffer.to<JsonObject>();

    root["ACTION"] = ROOT_PRESENT;
    root["SENDER_ID"] = mesh.getNodeId();
    root["RECEIVER_ID"] = nodeId;
    root["ROOT_ID"] = ROOT_ID;

    serializeJson(root, msg);

    Serial.printf("Root_Node: Sending ROOT_ID= %u to nodeID= %u\n", ROOT_ID, nodeId);
    mesh.sendSingle(nodeId, msg);
  }
}

//-----------------------changedConnectionCallback-----------------------
void changedConnectionCallback() {
  Serial.printf("Changed connections\n");
}

//-----------------------nodeTimeAdjustedCallback-----------------------
void nodeTimeAdjustedCallback(int32_t offset) {
  Serial.printf("Adjusted time %u. Offset = %d\n", mesh.getNodeTime(),offset);

  nodes = mesh.getNodeList();

  Serial.printf("Num nodes: %d\n", nodes.size());
  Serial.printf("Connection list:");

  SimpleList<uint32_t>::iterator node = nodes.begin();
  while (node != nodes.end()) {
    Serial.printf(" %u", *node);
    node++;
  }
  Serial.println();
}

//-----------------------delayReceivedCallback-----------------------
void delayReceivedCallback(uint32_t from, int32_t delay) {
  Serial.printf("Delay to node %u is %d us\n", from, delay);
}

//======================Communet Class======================
class Communet {
  private:
    ModeTypes MESH_MODE_ARG;

    String MESH_PREFIX_ARG;
    String MESH_PASSWORD_ARG;
    uint16_t MESH_PORT_ARG;

    String STATION_SSID_ARG;
    String STATION_PASSWORD_ARG;
    uint8_t STATION_CHANNEL_ARG;

    String HOSTNAME_ARG;

  public:
    //Default Constructor
    Communet() {
      MESH_MODE_ARG = AP_STA;

      MESH_PREFIX_ARG = "DEFAULT";
      MESH_PASSWORD_ARG = "DEFAULT";
      MESH_PORT_ARG = 5555;

      STATION_SSID_ARG = "DEFAULT";
      STATION_PASSWORD_ARG = "DEFAULT";
      STATION_CHANNEL_ARG = 6;

      HOSTNAME_ARG = "DEFAULT";
    }

    //MESH ONLY CONSTRUCTOR
    Communet(
      ModeTypes MESH_MODE,

      String MESH_PREFIX,
      String MESH_PASSWORD,
      uint16_t MESH_PORT
    ) {
      MESH_MODE_ARG = MESH_MODE;

      MESH_PREFIX_ARG = MESH_PREFIX;
      MESH_PASSWORD_ARG = MESH_PASSWORD;
      MESH_PORT_ARG = MESH_PORT;
    }

    //INTERNET ENABLED CONSTRUCTOR
    Communet(
      ModeTypes MESH_MODE,

      String MESH_PREFIX,
      String MESH_PASSWORD,
      uint16_t MESH_PORT,

      String STATION_SSID,
      String STATION_PASSWORD,

      String HOSTNAME
    ) {
      MESH_MODE_ARG = MESH_MODE;

      MESH_PREFIX_ARG = MESH_PREFIX;
      MESH_PASSWORD_ARG = MESH_PASSWORD;
      MESH_PORT_ARG = MESH_PORT;

      STATION_SSID_ARG = STATION_SSID;
      STATION_PASSWORD_ARG = STATION_PASSWORD;

      HOSTNAME_ARG = HOSTNAME;
    }

    //Methods

    //===================================================================
    void init(uint8_t NODE_ROLE = 0) {
      // Sensor pin/lib setup
      dht.begin(); // dht22
      pinMode(MOISTURE_PIN, INPUT);

      mesh.setDebugMsgTypes( ERROR | STARTUP | CONNECTION ); 

      if (NODE_ROLE == MEMBER) {
        STATION_SSID_ARG = MESH_PREFIX_ARG;
      }

      bool cont = true;
      while (cont) {
        int num = WiFi.scanNetworks(false, true);
        for (int i = 0; i < num; i++) {
          if(strcmp(WiFi.SSID(i).c_str(), STATION_SSID_ARG.c_str()) == 0) {
            STATION_CHANNEL_ARG = WiFi.channel(i);
            Serial.printf("Channel: %d\n", STATION_CHANNEL_ARG);
            Serial.printf("SSID: %s\n", WiFi.SSID(i).c_str());
            cont = false;
          }
        }
      }

      switch(MESH_MODE_ARG) {
        case AP:
          Serial.println("AP only mode");
          mesh.init(MESH_PREFIX_ARG, MESH_PASSWORD_ARG, &userScheduler, MESH_PORT_ARG, WIFI_AP, STATION_CHANNEL_ARG);
          break;

        case STA:
          Serial.println("STA only mode");
          mesh.init(MESH_PREFIX_ARG, MESH_PASSWORD_ARG, &userScheduler, MESH_PORT_ARG, WIFI_STA, STATION_CHANNEL_ARG);
          break;

        case AP_STA:
          Serial.println("AP & STA mode");
          mesh.init(MESH_PREFIX_ARG, MESH_PASSWORD_ARG, &userScheduler, MESH_PORT_ARG, WIFI_AP_STA, STATION_CHANNEL_ARG);
          break;

        default:
          break;
      }

      switch(NODE_ROLE) {
        case ROOT: {
          mesh.stationManual(
            STATION_SSID_ARG.c_str(), 
            STATION_PASSWORD_ARG.c_str()
          ); // Connects root node to internet
          mesh.setHostname(HOSTNAME_ARG.c_str());

          // WiFi.begin(STATION_SSID_ARG.c_str(), STATION_PASSWORD_ARG.c_str());

          // Serial.print("Connecting to WiFi");
          // unsigned long wifiTimeout = millis() + 15000;
          // while (WiFi.status() != WL_CONNECTED && millis() < wifiTimeout) {
          //   delay(500);
          //   Serial.print(".");
          // }
          // Serial.println();

          // if (WiFi.status() != WL_CONNECTED) {
          //   Serial.println("WiFi connection failed.");
          // }

          configTime(TIME_ZONE * 3600, 0, NTP_SERVER_1, NTP_SERVER_2);

          mesh.setRoot(true);
          mesh.setContainsRoot(true);
          ROOT_ID = mesh.getNodeId();

          if(mesh.isRoot()) {
            Serial.println("This Node is ROOT");
          }

          // Serial.println("Waiting for Firebase...");
          // unsigned long timeout = millis() + 10000;
          // while (!Firebase.ready() && millis() < timeout) {
          //   delay(100);
          // }
          // Serial.println("Firebase Ready");

          userScheduler.addTask(dataCollectionTask);
          dataCollectionTask.enable();
          break;
        }

        case MEMBER: {
          Serial.println("This Node is MEMBER");
          mesh.setRoot(false);
          break;
        }

        default:
          break;
      }

      Serial.printf("NODE_ID: %u\n", mesh.getNodeId());

      mesh.onReceive(&receivedCallback);
      mesh.onNewConnection(&newConnectionCallback);
      mesh.onChangedConnections(&changedConnectionCallback);
      mesh.onNodeTimeAdjusted(&nodeTimeAdjustedCallback);

      AP_IP = IPAddress(mesh.getAPIP());
    }

    uint8_t stop() {
      mesh.stop();
      return 1;
    }

    void update() {
      mesh.update();
    }

    uint32_t getRoot() {
      try {
        if(ROOT_ID > 0) {
          return ROOT_ID;
        } else {
          throw ("No ROOT_ID found");
        }
      } catch(String error) {
        Serial.printf("ERROR: %s\n", error.c_str());
      }
    }
};

#endif