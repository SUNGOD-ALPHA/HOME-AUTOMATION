#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/event_groups.h>
#include <WiFi.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <Firebase.h>
#include <Firebase_ESP_Client.h>
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>

#define wifi_led 14

//========== firebase==========//
#define API_KEY  "............................................"
#define DB_URL   "............................................"
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;
bool firebaseReady = false;

//========== WIFI =============//
# define WIFI_SSID ".............."                      // wifi name
# define WIFI_PASSWORD ".........."                // wifi password
# define WIFI_CONNECTED_BIT (1<<0)               /* this bit is used to store
the value to check if wifi is connected or not 
wifi not connected Binary 00000000    Decimal 0  THIS is CLEAR
wifi is  connected Binary 00000001    Decimal 1  THIS is SET*/
//==========Appliances==========//
#define NUM_APPLIANCES 2
#define SWT_HOLD_MS 3000
#define FAN_SWT 32      // SWITCH_PIN_0        
#define LIGHT_SWT 33    // SWITCH_PIN_1

typedef enum{SRC_NONE, SRC_SWT, SRC_CLOUD} Source; // this define the sources form where the changes can happen
const uint8_t SWTPINS[NUM_APPLIANCES]={FAN_SWT,LIGHT_SWT};
typedef struct 
{
  uint8_t     pin;
  bool        state;
  Source      lastsource;
  TickType_t  lastswitchtick;
} Appliance;
const char *applianceNames[NUM_APPLIANCES] = { "fan", "light" };
Appliance appliances[NUM_APPLIANCES]={
  {26,false,SRC_NONE,0},{27,false,SRC_NONE,0}    // 26 fan and 27 light i guess
};

typedef struct 
{
  uint8_t id;
  bool    state;
} SwitchEvent;

//========== RTOS OBJECT===========//
EventGroupHandle_t wifieventgroup;  //It allows different tasks to communicate with each other.
SemaphoreHandle_t stateMUTUX;
QueueHandle_t switchqueue;

// Relay module is active-low: LOW = relay ON, HIGH = relay OFF.
void relayWrite(uint8_t pin, bool on) {
  digitalWrite(pin, on ? LOW : HIGH);
}

void applyCloudCommand(uint8_t i, bool wanted) {
  if (xSemaphoreTake(stateMUTUX, pdMS_TO_TICKS(100)) != pdTRUE) return;

  bool switchRecentlyMoved =
      (xTaskGetTickCount() - appliances[i].lastswitchtick) < pdMS_TO_TICKS(SWT_HOLD_MS);

  if (!switchRecentlyMoved && appliances[i].state != wanted) {
    appliances[i].state = wanted;
    appliances[i].lastsource = SRC_CLOUD;
    relayWrite(appliances[i].pin, wanted);
    Serial.printf("Cloud: appliance %d -> %s\n", i, wanted ? "ON" : "OFF");
    SwitchEvent ev = { i, wanted };
    xQueueSend(switchqueue, &ev, 0);
  }

  xSemaphoreGive(stateMUTUX);
}

void WIFITASK(void*pv){
  uint32_t backoff = 1000; // this is in ms this stores Waiting time before attempting reconnection
  for(;;){
    if(WiFi.status() == WL_CONNECTED){
      xEventGroupSetBits(wifieventgroup,WIFI_CONNECTED_BIT);       // this sets wifieventgroup to 1 (wifi connected)
      backoff = 1000;
      digitalWrite(wifi_led,HIGH);
      vTaskDelay(pdMS_TO_TICKS(2000));  //delay
    }else{
      xEventGroupClearBits(wifieventgroup,WIFI_CONNECTED_BIT);      // this clear wifieventgroup to 0 (indicating WIFI disconnected)
      digitalWrite(wifi_led,LOW);
      Serial.printf("WIFI: RECONNECTING (wait %lu ms)\n",backoff);  // Prints the reconnection status in the Serial Monitor. %lu displays an unsigned long integer.
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
      vTaskDelay(pdMS_TO_TICKS(backoff));
      if(backoff < 30000){
        backoff *=2;
      }
    }
  }
}

void firebaseInit() {
  config.api_key = API_KEY;
  config.database_url = DB_URL;
  config.token_status_callback = tokenStatusCallback;

  // Empty email and password means anonymous sign-in.
  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase: anonymous sign-in OK");
    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);
    firebaseReady = true;
  } else {
    Serial.printf("Firebase: sign-in failed: %s\n", config.signer.signupError.message.c_str());
    firebaseReady = false;
  }
}

void CLOUDTASK(void*pv){

 TickType_t lastwake;        //   TickType_t is a FreeRTOS data type. It stores time in FreeRTOS ticks.

  for(;;){
    xEventGroupWaitBits(wifieventgroup,WIFI_CONNECTED_BIT,pdFALSE,pdTRUE,portMAX_DELAY);

      /* wifieventgroup	        Event Group to monitor
         WIFI_CONNECTED_BIT	    Bit to wait for
         pdFALSE	              Do not clear the bit after receiving it
         pdTRUE	                Wait until all specified bits are set
         portMAX_DELAY	        Wait indefinitel*/
     
     lastwake = xTaskGetTickCount();            // It returns the current system tick count.
    while(xEventGroupGetBits(wifieventgroup) & WIFI_CONNECTED_BIT) // if both are 1(true) then only the loop executes if wifi is disconnected so 0(clear) then no loop
    {
      if(!firebaseReady) firebaseInit();
      if (Firebase.ready()) {

  // 1. Push pending switch changes, and set the command to match.
  SwitchEvent ev;
  while (xQueueReceive(switchqueue, &ev, 0) == pdTRUE) {
    char path[64];

    snprintf(path, sizeof(path), "/%s/state", applianceNames[ev.id]);
    Firebase.RTDB.setBool(&fbdo, path, ev.state);

    snprintf(path, sizeof(path), "/%s/command", applianceNames[ev.id]);
    Firebase.RTDB.setBool(&fbdo, path, ev.state);
  }
     Serial.println("WIFI CONNECTED CLOUD SYNCING");
  // 2. Pull cloud commands and apply them under the conflict rule.
 
for (int i = 0; i < NUM_APPLIANCES; i++) {
  char path[64];
  snprintf(path, sizeof(path), "/%s/command", applianceNames[i]);

  if (Firebase.RTDB.getString(&fbdo, path)) {
    String v = fbdo.stringData();
     v.replace("\"", "");   // remove any quotes around the text
     bool wanted = (v == "true" || v == "1");
     applyCloudCommand(i, wanted);
  }else {
    Serial.printf("DEBUG %s read failed: %s\n", applianceNames[i], fbdo.errorReason().c_str());
  }
}
  }
  vTaskDelayUntil(&lastwake, pdMS_TO_TICKS(1000)); // delay is lastwake time + 5sec (lastWake = 100 seconds,, delay = 100 + 5 = 105 seconds)
}   
     Serial.println("WIFI DISCONNECTED CLOUD SYNC PAUSED");
    }

    
  }


void SWITCHTASK(void*pv){

     bool lastinp[NUM_APPLIANCES];
    
     for(int i = 0; i<NUM_APPLIANCES; i++){        // this for loop check for last input state
      pinMode(SWTPINS[i], INPUT_PULLUP);
      lastinp[i] = digitalRead(SWTPINS[i]);
     }

     for(;;){
      for(int i = 0; i<NUM_APPLIANCES;i++){
        bool curinp = digitalRead(SWTPINS[i]);
        
        if(curinp != lastinp[i]){
          vTaskDelay(pdMS_TO_TICKS(30));
          if(digitalRead(SWTPINS[i]) == curinp){
            lastinp[i] = curinp;
            bool newState = !curinp;
            if(xSemaphoreTake(stateMUTUX, pdMS_TO_TICKS(100)) == pdTRUE){
              relayWrite(appliances[i].pin, newState);
              appliances[i].state = newState;
              appliances[i].lastsource = SRC_SWT;
              appliances[i].lastswitchtick = xTaskGetTickCount();
              xSemaphoreGive(stateMUTUX);
            }
            SwitchEvent ev = {(uint8_t)i, newState};
            xQueueSend(switchqueue, &ev , 0);
            Serial.printf("Switch %d -> %s\n", i, newState ? "ON" : "OFF");
          }
        }

      }
       vTaskDelay(pdMS_TO_TICKS(10));
     }

}
// Apply a cloud command only if the switch has been still for SWITCH_HOLD_MS.

void setup() {
  Serial.begin(115200);
  pinMode(wifi_led,OUTPUT);
for(int i = 0; i<NUM_APPLIANCES;i++){
  pinMode(appliances[i].pin,OUTPUT);
  relayWrite(appliances[i].pin, false);
}

  wifieventgroup = xEventGroupCreate();   // this create a event group and stores it in the handle of wifieventgroup
  stateMUTUX = xSemaphoreCreateMutex();
  switchqueue = xQueueCreate(10, sizeof(SwitchEvent));

  if (wifieventgroup == NULL || stateMUTUX == NULL || switchqueue == NULL){
    Serial.println(" FAILED TO CREATE EVENT GROUP");
    while(true){}                                // We use while(true) inside if to stop the programe from creating tasks when Event Group creation fails.
  }
  xTaskCreatePinnedToCore(WIFITASK, "WIFI Connection task",4096,NULL,2,NULL,1);
  xTaskCreatePinnedToCore(CLOUDTASK, "CLOUD Connection task",8192,NULL,1,NULL,1);
   xTaskCreatePinnedToCore(SWITCHTASK, "SWITCH INPUT task", 4096, NULL, 3, NULL, 1);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
