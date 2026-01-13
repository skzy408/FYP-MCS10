//-----------------------Custom Library w/painlessMesh-----------------------
#include "mesh.hpp"

//-----------------------Hardware Libraries-----------------------
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>

//-----------------------Software Libraries-----------------------
#include <TaskScheduler.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>

//-----------------------Global Variables-----------------------
#define BAUD_RATE           115200

//-----------------------Networking-----------------------
#define MESH_PREFIX         "MCS10" //Network SSID
#define MESH_PASSWORD       "MCS10MESH"//Network Password
#define MESH_PORT           3030

#define STATION_SSID        ""//AP | Router SSID
#define STATION_PASSWORD    ""//AP | Router Password

#define HOSTNAME            "MCS10-MESH"

//-----------------------Hardware Definitions-----------------------
#define RUN_LED_PIN     2

//-----------------------Firebase-----------------------
#define DATABASE_URL        "mcs10-fyp-2025-default-rtdb.asia-southeast1.firebasedatabase.app"

#define API_KEY             59524295803

#define USER_EMAIL          ""
#define USER_PASSWORD       ""

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

//-----------------------Timer-----------------------
enum {
  TIM_0,
  TIM_1,
  TIM_2,
  TIM_3,
  TIM_4,
  TIM_5
};

#define TIMOUT  0
#define TIMSET  1

unsigned long time0_data, time1_data, time2_data, time3_data, time4_data, time5_data;
unsigned long time0_set, time1_set, time2_set, time3_set, time4_set, time5_set;
uint32_t tim0, tim1, tim2, tim3, tim4, tim5;
uint8_t seq0_num, seq1_num, seq2_num, seq3_num, seq4_num, seq5_num;

Communet communet(
  AP_STA,
  MESH_PREFIX,
  MESH_PASSWORD,
  MESH_PORT,
  STATION_SSID,
  STATION_PASSWORD,
  HOSTNAME
);

//-----------------------Define Functions-----------------------
void sequence0(void);
void sequence1(void);
uint8_t set_timer_milli_sec(uint8_t timer_number, unsigned long time_set_value);
uint8_t timer_milli_sec(uint8_t timer_number);
void tokenStatusCallback(TokenInfo info);

//========================Setup========================
void setup() {
  tim0 = tim1 = tim2 = tim3 = tim4 = tim5 = 0;
  seq0_num = seq1_num = seq2_num = seq3_num = seq4_num = seq5_num = 0;

  Serial.begin(BAUD_RATE);
  pinMode(RUN_LED_PIN, OUTPUT);
  
  // Initialize Mesh
  communet.init(ROOT);

  config.api_key = API_KEY;

  auth.user.email = "";
  auth.user.password = "";

  config.database_url = DATABASE_URL;

  config.signer.test_mode = true;

  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);
  Serial.println("Initialized Firebase");
  // Firebase.reconnectNetwork(true);
}
//========================Setup Ends========================

//========================Loop========================
void loop() {
  communet.update();
  sequence0();
}
//========================Loop Ends========================

//========================Timer Sequences========================
// blink timer
void sequence0(void) {
  switch(seq0_num) {
    case 0:
      if(timer_milli_sec(TIM_0) == TIMOUT) {
        set_timer_milli_sec(TIM_0, 500);
        digitalWrite(RUN_LED_PIN, HIGH);
        seq0_num = 10;
      }
      break;
    
    case 10:
      if(timer_milli_sec(TIM_0) == TIMOUT) {
        set_timer_milli_sec(TIM_0, 500);
        digitalWrite(RUN_LED_PIN, LOW);
        seq0_num = 0;
      }
      break;

    default:
      break;
  }
}

// i2c scan timer
void sequence1(void) {
  switch(seq1_num) {
    case 0:
      if(timer_milli_sec(TIM_1) == TIMOUT) {
        set_timer_milli_sec(TIM_1, 5000);

        byte error, address;
        uint8_t nDevices;

        Serial.println("Scanning...");

        nDevices = 0;
        for (address = 1; address < 127; address++ ) {
          Wire.beginTransmission(address);
          error = Wire.endTransmission();

          if (error == 0) {
            Serial.print("HARDWARE: I2C device found at address 0x");
            if (address < 16) {
              Serial.print("0");
            }
            Serial.print(address, HEX);
            Serial.println("  !");
            nDevices++;
          } else if (error == 4) {
            Serial.print("HARDWARE: Unknown error at address 0x");
            if (address < 16) {
              Serial.print("0");
            }
            Serial.println(address, HEX);
          }
        }

        if (nDevices == 0) {
          Serial.println("HARDWARE: No I2C devices found\n");
        } else {
          Serial.println("HARDWARE: I2C_SCAN done\n");
        }
          
        seq1_num = 0;
      }
      break;

    default:
      break;
  }
}
//========================Timer Sequences Ends========================

//==================================Timer Functions==================================
uint8_t set_timer_milli_sec(uint8_t timer_number, unsigned long time_set_value) {
  switch (timer_number)
  {
    case TIM_0: time0_data = millis(); time0_set = time_set_value; tim0 = TIMSET; return 1; break;
    case TIM_1: time1_data = millis(); time1_set = time_set_value; tim1 = TIMSET; return 1; break;
    case TIM_2: time2_data = millis(); time2_set = time_set_value; tim2 = TIMSET; return 1; break;
    case TIM_3: time3_data = millis(); time3_set = time_set_value; tim3 = TIMSET; return 1; break;
    case TIM_4: time4_data = millis(); time4_set = time_set_value; tim4 = TIMSET; return 1; break;
    case TIM_5: time5_data = millis(); time5_set = time_set_value; tim5 = TIMSET; return 1; break;
    default: return 0; break;
  }
}

uint8_t timer_milli_sec(uint8_t timer_number) {
  switch (timer_number)
  {
    case TIM_0: if (tim0) { if ((millis() - time0_data) >= time0_set) { tim0 = TIMOUT; } } return tim0; break;
    case TIM_1: if (tim1) { if ((millis() - time1_data) >= time1_set) { tim1 = TIMOUT; } } return tim1; break;
    case TIM_2: if (tim2) { if ((millis() - time2_data) >= time2_set) { tim2 = TIMOUT; } } return tim2; break;
    case TIM_3: if (tim3) { if ((millis() - time3_data) >= time3_set) { tim3 = TIMOUT; } } return tim3; break;
    case TIM_4: if (tim4) { if ((millis() - time4_data) >= time4_set) { tim4 = TIMOUT; } } return tim4; break;
    case TIM_5: if (tim5) { if ((millis() - time5_data) >= time5_set) { tim5 = TIMOUT; } } return tim5; break;
    default: return 1; break;
  }
}
//==================================Timer Functions Ends==================================

//==================================Token Status Callback==================================
void tokenStatusCallback(TokenInfo info) {
  Serial.printf("Token status: %s\n", info.status == token_status_ready ? "Ready" : "Not Ready");
}
//==================================Token Status Callback Ends==================================
