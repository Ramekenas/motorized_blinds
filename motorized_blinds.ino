/*
    This sketch shows the Ethernet event usage

*/

// Important to be defined BEFORE including ETH.h for ETH.begin() to work.
// Example RMII LAN8720 (Olimex, etc.)
#ifndef ETH_PHY_MDC
#define ETH_PHY_TYPE ETH_PHY_LAN8720
#if CONFIG_IDF_TARGET_ESP32
#define ETH_PHY_ADDR  0
#define ETH_PHY_MDC   23
#define ETH_PHY_MDIO  18
#define ETH_PHY_POWER -1
#define ETH_CLK_MODE  ETH_CLOCK_GPIO0_IN
#elif CONFIG_IDF_TARGET_ESP32P4
#define ETH_PHY_ADDR  0
#define ETH_PHY_MDC   31
#define ETH_PHY_MDIO  52
#define ETH_PHY_POWER 51
#define ETH_CLK_MODE  EMAC_CLK_EXT_IN
#endif
#endif

//#define _HOSTNAME_ "esp32-eth01"
#define _HOSTNAME_ "blinds"
#include <NetworkUdp.h>
#include "ArduinoOTA.h"
//#include <ArduinoOTA.h>
#include <ETH.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
//#include "freertos/FreeRTOS.h"

#include <HTML.h>

#define STP_PIN 15
#define DIR_PIN 14
#define SLP_PIN 12
#define ADC_PIN 35

#define _STOP_DELAY_ 10000


static bool eth_connected = false;
static bool error=false;
struct Home_Pos
{
    uint16_t closed=0;
    uint16_t open=4096;
    uint16_t speed=300;
    uint16_t acc=1;
};

Home_Pos blinds;
Preferences settings;
NetworkServer server;
TaskHandle_t LogicTaskHandle = NULL;
TaskHandle_t ServoTaskHandle = NULL;

enum   HTTP_request_types { _GET_ , _POST_ ,_PUT_, _DELETE_ , _CONNECT_, _TRACE_, _PATCH_ , _OPTIONS_ , _HEAD_ };
char header_plain[]="HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nAccess-Control-Allow-Origin: *\r\n";
char header_json[]="HTTP/1.1 200 OK\r\nContent-Type: text/json\r\nAccess-Control-Allow-Origin: *\r\n";
char header_html[]="HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nAccess-Control-Allow-Origin: *\r\n";
char minimal_response[]="HTTP/1.1 200 OK\r\nContent-length: 0\r\n\r\n";
char error_response[]="HTTP/1.1 500 Internal Server Error\r\nContent-length: 0\r\n\r\n";
char message[100];
uint8_t buff[2048];
char send_buff[20000];
uint16_t len;
uint16_t full_range = 4095; 
double adc_val = 0;
double filtering = 0.06;
int request_type=-1;
uint32_t dir=0,tmp=0,speed=400,acc=10;
//bool debug=true;
bool debug=false;
//#define DEBUG

// servo task
volatile bool servo_task_go = false;
volatile int32_t steps=0;
volatile uint32_t servo_target_pos = 4095/2;
volatile uint32_t servo_target_acc=10;
volatile uint32_t servo_target_speed=400;
volatile uint32_t servo_target_delay = _STOP_DELAY_;
static uint32_t _acc_delay = micros();
static uint32_t _acc_speed = 0;
// \servo task

// ota
uint32_t last_ota_time = 0;
// \ota




// WARNING: onEvent is called from a separate FreeRTOS task (thread)!
void onEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_START:
      Serial.println("ETH Started");
      // The hostname must be set after the interface is started, but needs
      // to be set before DHCP, so set it from the event handler thread.
      ETH.setHostname(_HOSTNAME_);
      break;
    case ARDUINO_EVENT_ETH_CONNECTED: Serial.println("ETH Connected"); break;
    case ARDUINO_EVENT_ETH_GOT_IP:
      Serial.println("ETH Got IP");
      Serial.println(ETH);
      eth_connected = true;
      break;
    case ARDUINO_EVENT_ETH_LOST_IP:
      Serial.println("ETH Lost IP");
      eth_connected = false;
      break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
      Serial.println("ETH Disconnected");
      eth_connected = false;
      break;
    case ARDUINO_EVENT_ETH_STOP:
      Serial.println("ETH Stopped");
      eth_connected = false;
      break;
    default: break;
  }
}

void testClient(const char *host, uint16_t port) {
  Serial.print("\nconnecting to ");
  Serial.println(host);

  NetworkClient client;
  if (!client.connect(host, port)) {
    Serial.println("connection failed");
    return;
  }
  client.printf("GET / HTTP/1.1\r\nHost: %s\r\n\r\n", host);
  while (client.connected() && !client.available());
  while (client.available()) {
    Serial.write(client.read());
  }

  Serial.println("closing connection\n");
  client.stop();
}


uint16_t findInJSON(uint8_t* json, uint16_t json_len, const char* target, uint16_t target_len, char* buff, uint16_t buff_len)
{
    bool in_brackets=false;
    bool escape=false;
    uint16_t p3=0;
    //Serial.print("json_len: "); Serial.print(json_len); Serial.print("; target_len: "); Serial.println(target_len);
    memset(buff,0,buff_len);
    uint16_t symbolsFound=0;
        for(uint16_t p1=0;p1<json_len;p1++)
        {
            p3=0;
            for(uint16_t p2=p1; p2<json_len; p2++)
            {
                if(char(json[p2]) == '"' && false == in_brackets)
                {in_brackets=true;}
                else
                {in_brackets=false;}

                //Serial.print("json[p2]: "); Serial.print(char(json[p2])); Serial.print("; target[p3]: "); Serial.print(target[p3]);Serial.print("; is equal: ");Serial.println(char(json[p2])==target[p3]);
                if((char(json[p2]) == target[p3]) && (p3 < target_len))
                {
                    //Serial.print("check successful, p3: "); Serial.println(p3);
                    if(p3==(target_len-1))
                    {
                        for(uint16_t j=0; j<buff_len; j++)
                        {
                            if(char(json[j+p2+1]) != ',')
                            {
                                buff[j] = json[j+p2+1];
                                symbolsFound++;
                            }
                            else
                            {
                                return symbolsFound;
                            }
                        }

                    }
                }
                else
                { break; }
                p3++;

                if(char(json[p2]) == '\\') // do this last so it would show what last caracter was.
                {escape=true;}
                else
                {escape=false;}
            }
        }

    return 0;
}

uint32_t getFromJson(uint8_t* json, uint16_t json_len, const char* target, uint16_t target_len)
{
    char foundBuff[20];
    uint32_t foundLen=0;
    foundLen = findInJSON(json, json_len, target, target_len-1, foundBuff, sizeof(foundBuff)); // target_len-1 because of the null termination char.

    //Serial.print("foundLen: "); Serial.println(foundLen);
    //for(uint16_t i = 0; i<foundLen; i++)
    //{ Serial.print(foundBuff[i]); }
    //Serial.println();

    if(foundLen)
    {
        if(debug)
        {
            Serial.print("target: ");
            Serial.println(target);
            Serial.print("value: ");
            Serial.println(atoi(foundBuff));
        }
        error=false;
        return atoi(foundBuff);
    }

    error=true;
    return 0;
}
//enum   HTTP_request_types { _GET_ , _POST_ ,_PUT_, _DELETE_ , _CONNECT_, _TRACE_, _PATCH_ , _OPTIONS_ , _HEAD_ };
uint32_t parseHeader(NetworkClient conn, int* request_type, uint8_t* buff, uint16_t buff_len)
{
    // consume request line
    uint32_t i=0;
    uint32_t srcPtr=0;
    char __buff[10];

    uint32_t beginTime = micros();
    while(true && micros() - beginTime < 10000)
    {
        if(conn.available())
        {
            if(i<buff_len)
            {
                buff[i] = conn.read();
                if(buff[i] == '\r' || buff[i] == '\n' )
                {
                    i++;
                    while(conn.peek() == '\r' || conn.peek()== '\n')
                    {conn.read();} // clear the rest of the line 
                    break;
                }
                i++;
            }
            else
            {
                error=true;
                break;
            }
        }
        else
        {
            yield();
        }
    }
    buff[i] = '\0';
    #ifdef DEBUG
    if(debug) 
    {
        Serial.write('\n');
        Serial.println("request line read in:");
        Serial.println((char*)buff);
    }
    #endif

    // parse method
    if( !(buff[0] >=65 && buff[0]<= 90 || buff[0] >=97 && buff[0]<= 122 ) ) // if first char is not a "normal letter" 500
    {
        error=true;
        return 500;
    }

    i=0;
    memset(__buff,'\0',sizeof(__buff));

    while(buff[i] != ' ')
    {
        //__buff[i] = conn.read();
        __buff[i] = buff[i];
        #ifdef DEBUG
        if(debug) { Serial.write(__buff[i]); }
        #endif
        if(i>=sizeof(__buff))
        {
            error=true;
            return 500;
        }
        i++;

    }

    // step over the left over single space SP
    i++;


    // parse method
    if(0 == strcmp(__buff,"GET"))
    { *request_type = _GET_; }
    else if(0 == strcmp(__buff,"POST"))
    { *request_type = _POST_; }
    else if(0 == strcmp(__buff,"PUT"))
    { *request_type = _PUT_; }
    else if(0 == strcmp(__buff,"PATCH"))
    { *request_type = _PATCH_; }
    else if(0 == strcmp(__buff,"DELETE"))
    { *request_type = _DELETE_; }
    else if(0 == strcmp(__buff,"CONNECT"))
    { *request_type = _CONNECT_; }
    else if(0 == strcmp(__buff,"TRACE"))
    { *request_type = _TRACE_; }
    else if(0 == strcmp(__buff,"OPTIONS"))
    { *request_type = _OPTIONS_; }
    else if(0 == strcmp(__buff,"HEAD"))
    { *request_type = _HEAD_; }
    else
    { 
        *request_type = -1;
        error=true;
        return 500;
    }
    #ifdef DEBUG
    if(debug) { Serial.write('\n'); Serial.print("method parsed: "); Serial.println(*request_type);  }
    #endif


    //parse url
    srcPtr = i;
    i=0;

    #ifdef DEBUG
    if(debug) 
    { 
        Serial.print((char*)buff+srcPtr);
        Serial.print('\n');
    }
    #endif

    while(buff[srcPtr] != ' ')
    {
        #ifdef DEBUG
        if(debug) { Serial.print((char)buff[srcPtr]); }
        #endif
        if(srcPtr<buff_len && i < 200)
        {
            buff[i] = buff[srcPtr];

            #ifdef DEBUG
            if(debug)
            { Serial.write((char)buff[i]); }
            #endif

            i++;
            srcPtr++;
        }
        else {
            error=true;
            return 500;
        }

    }

    // clear the rest of the buffer
    memset(buff+i, '\0', buff_len -i );

    #ifdef DEBUG
    if(debug)
    {
        Serial.write('\n');
        Serial.print((char*)buff);
        Serial.write('\n');
        Serial.println("url read in");
    }
    #endif

    error=false;
    return 200;
}

inline void doStepDecel(uint32_t speed, uint32_t acc)
{
    adc_val -= filtering*(adc_val-analogRead(ADC_PIN));

    digitalWrite(STP_PIN,HIGH);
    delayMicroseconds(servo_target_delay);
    //vTaskDelay(servo_target_delay/1000);
    digitalWrite(STP_PIN,LOW);
    delayMicroseconds(servo_target_delay);
    //vTaskDelay(servo_target_delay/1000);
    if((micros() - _acc_delay) > 10000)
    {
        _acc_delay = micros();
        //if(1000000/(servo_target_delay*2) < speed)
        if((_acc_speed-acc) > speed)
        {
            _acc_speed -= acc;
            servo_target_delay = 1000000/(_acc_speed*2);
            //servo_target_delay -= acc;
        }
        else
        {
            _acc_speed = speed;
            servo_target_delay = 1000000/(_acc_speed*2);
        }
       // Serial.print("servo_target_delay: ");
       // Serial.println(servo_target_delay);
       // Serial.print("speed: ");
       // Serial.println(speed);
       // Serial.print("acc: ");
       // Serial.println(acc);
    }
}
inline void doStep(uint32_t speed, uint32_t acc)
{
    adc_val -= filtering*(adc_val-analogRead(ADC_PIN));

    digitalWrite(STP_PIN,HIGH);
    delayMicroseconds(servo_target_delay);
    //vTaskDelay(servo_target_delay/1000);
    digitalWrite(STP_PIN,LOW);
    delayMicroseconds(servo_target_delay);
    //vTaskDelay(servo_target_delay/1000);
    if((micros() - _acc_delay) > 10000)
    {
        _acc_delay = micros();
        //if(1000000/(servo_target_delay*2) < speed)
        if((_acc_speed+acc) < speed)
        {
            _acc_speed += acc;
            servo_target_delay = 1000000/(_acc_speed*2);
            //servo_target_delay -= acc;
        }
        else
        {
            _acc_speed = speed;
            servo_target_delay = 1000000/(_acc_speed*2);
        }
       // Serial.print("servo_target_delay: ");
       // Serial.println(servo_target_delay);
       // Serial.print("speed: ");
       // Serial.println(speed);
       // Serial.print("acc: ");
       // Serial.println(acc);
    }
}

void runTo( uint16_t pos, uint16_t speed, uint16_t acc)
{
    //servo_target_delay = 2000;
    //digitalWrite(SLP_PIN,HIGH);
   // if(adc_val>pos)
   // {
   //     digitalWrite(DIR_PIN,1);
   //     while(adc_val > pos)
   //     { doStep(speed, acc); }
   // }
   // else
   // { 
   //     digitalWrite(DIR_PIN,0);
   //     while(adc_val < pos)
   //     { doStep(speed, acc); }
   // }

    //digitalWrite(SLP_PIN,LOW);
   servo_target_pos = pos;
   //_acc_speed = 200;
   _acc_speed = 1000000/(2*_STOP_DELAY_);
   servo_task_go = true;
   servo_target_acc = acc;
   servo_target_speed = speed;


}

void mainLoop(void* parameter)
{
    while(true)
    {
        ArduinoOTA.handle();

        NetworkClient conn = server.accept();
        if(conn)
        {
            if(parseHeader(conn, &request_type, buff, sizeof(buff)) != 200)
            {
                conn.write(error_response,sizeof(error_response));
                conn.stop();
            }
            if(debug)
            {
                Serial.print("url: "); Serial.print((char*)buff); Serial.print(", conn type: "); Serial.print(request_type);Serial.print(", from: "); Serial.print(conn.remoteIP()); Serial.print(", on port: "); Serial.println(conn.remotePort());
            }
            if(request_type == -1)
            {
                conn.write(error_response,sizeof(error_response));
                conn.stop();
            }
            else if(request_type == _GET_)
            {
                if(0==strcmp((const char*)buff,"/pos") )
                {
                    len=sprintf(message,"{\"adc_val\": %u}",uint16_t(adc_val));
                    len=sprintf(send_buff,"%sContent-Length:%d\r\n\r\n%s",header_json,len,message);
                    conn.write(send_buff,len);
                    conn.stop();
                }
                else if(0==strcmp((const char*)buff,"/") )
                {
                    //len=sprintf(message,"%s",(char*)webPage);
                    len=sprintf(send_buff,"%sContent-Length:%d\r\n\r\n%s",header_html,sizeof(webPage),(char*)webPage);
                    conn.write(send_buff,len);
                    conn.stop();
                }

            }
            else if(request_type == _PUT_)
            {
                if(0==strcmp((const char*)buff,"/update") )
                {
                    // Download the update
                    while ((len = conn.read(buff, sizeof(buff))) > 0) 
                    {
                      if (Update.write(buff, len) != len) 
                      {
                        Serial.println("Firmware update failed");
                        break;
                      }
                    }

                    // Finish the update process
                    if (Update.end()) 
                    {
                        Serial.println("Firmware update successful");
                        if (Update.isFinished()) 
                        {
                            // Set the new firmware as the active partition
                            ESP.restart();
                        }
                    } 
                    else 
                    {
                        Serial.println("Firmware update failed");
                    }
                }
            }
            else
            {
                memset(buff, 0, sizeof(buff));
                if(1000 < conn.available())
                {
                    conn.flush();
                }
                else
                {
                    len=conn.read(buff,sizeof(buff));
                }


                if(debug)
                {
                    Serial.println("received: -------------------------------------");
                    for(int i = 0;i<len;i++)
                    { Serial.print(char(buff[i])); }
                    Serial.println("\n-----------------------------------------------");
                }

                    //foundLen = findInJSON(buff, len, "dir:", sizeof("dir:")-1, foundBuff, sizeof(foundBuff));
                tmp=getFromJson(buff, len, "stop:", sizeof("stop:"));
                if(!error)
                {
                    servo_task_go = false; 
                }
                tmp=getFromJson(buff, len, "dir:", sizeof("dir:"));
                if(!error) 
                {
                    dir=tmp;
                    digitalWrite(DIR_PIN,dir);
                }
                tmp=getFromJson(buff, len, "steps:", sizeof("steps:"));
                if(!error)
                {
                    steps=tmp;
                }
                tmp=getFromJson(buff, len, "speed:", sizeof("speed:"));
                if(!error)
                {
                    speed=tmp;
                    //servo_target_delay = 20000;
                }
                tmp=getFromJson(buff, len, "acc:", sizeof("acc:"));
                if(!error)
                {
                    //acc=1-float(tmp)/1000;
                    acc=tmp;
                    if(debug)
                    {
                        Serial.print("acc: "); Serial.println(acc);
                    }
                }
                tmp=getFromJson(buff, len, "filtering:", sizeof("filtering:"));
                if(!error)
                {
                    filtering=double(tmp)/1000;
                    if(debug)
                    {
                        Serial.print("filtering: "); Serial.println(filtering);
                    }
                }
                tmp=getFromJson(buff, len, "bits:", sizeof("bits:"));
                if(!error)
                {
                    analogReadResolution(tmp);
                    full_range = pow(2,tmp); 
                    if(debug)
                    {
                        Serial.print("bits: "); Serial.println(tmp);
                    }
                }
                tmp=getFromJson(buff, len, "center:", sizeof("center:"));
                if(!error && 1==tmp)
                {
                    if(debug)
                    {
                        Serial.print("before center adc_val: "); Serial.println(adc_val);
                    }
                    runTo(full_range/2,speed,acc);
                    if(debug)
                    {
                        Serial.print("after center adc_val: "); Serial.println(adc_val);
                    }
                }
                tmp=getFromJson(buff, len, "set_open:", sizeof("set_open:"));
                if(!error)
                {
                    if(debug)
                    {
                        Serial.print("setting open pos: "); Serial.println(adc_val);
                    }
                    double tempF = filtering;
                    filtering = 0.001;
                    delay(10);
                    blinds.open = adc_val;
                    filtering = tempF;
                    settings.putBytes("settings", &blinds, sizeof(blinds));
                }
                tmp=getFromJson(buff, len, "set_closed:", sizeof("set_closed:"));
                if(!error)
                {
                    if(debug)
                    {
                        Serial.print("setting closed pos: "); Serial.println(adc_val);
                    }
                    double tempF = filtering;
                    filtering = 0.001;
                    delay(10);
                    blinds.closed = adc_val;
                    filtering = tempF;
                    settings.putBytes("settings", &blinds, sizeof(blinds));
                }
                tmp=getFromJson(buff, len, "go_open:", sizeof("go_open:"));
                if(!error)
                {
                    if(debug)
                    {
                        Serial.print("going open: "); Serial.println(adc_val);
                    }
                    runTo(blinds.open, speed, acc);
                    settings.putBytes("settings", &blinds, sizeof(blinds));
                }
                tmp=getFromJson(buff, len, "go_closed:", sizeof("go_closed:"));
                if(!error)
                {
                    if(debug)
                    {
                        Serial.print("going closed: "); Serial.println(adc_val);
                    }
                    runTo(blinds.closed, speed, acc);
                    settings.putBytes("settings", &blinds, sizeof(blinds));
                }
                tmp=getFromJson(buff, len, "open_to:", sizeof("open_to:"));
                if(!error)
                {
                    uint16_t pos_tmp = (blinds.open - blinds.closed)*tmp/100 + blinds.closed;
                    runTo(pos_tmp,speed,acc);
                    if(debug)
                    {
                        Serial.print("opening to: "); Serial.println(tmp);
                    }
                }
                tmp=getFromJson(buff, len, "debug:", sizeof("debug:"));
                if(!error)
                {
                    debug=!debug;
                    //Serial.print("Task ");
                    //vTaskList(message); <- this shit works once for some reason, crashes RTOS corrupts task, but verbose mode shows nothing. watchdog does nothing...
                    //Serial.print(" info:");
                    //Serial.println(message);
                }

                //Serial.println(sizeof(&snd_buff));
                //Serial.println(sizeof(&send_buff));


                //memset(send_buff,0xFF, sizeof(send_buff));
                //len=sprintf(message,"hi from %lu.%lu.%lu.%lu\nadc_val: %u\n",conn.localIP()%256,(conn.localIP()>>8)%256,(conn.localIP()>>16)%256,conn.localIP()>>24,uint16_t(adc_val));
                //len=sprintf(message,"{\"adc_val\": %u}",uint16_t(adc_val));
                //len=sprintf(send_buff,"%sContent-Length:%d\r\n\r\n%s",header_plain,len,message);
                //len=sprintf(send_buff,"%sContent-Length:%d\r\n\r\n%s",header_json,len,message);
                //conn.write(send_buff,len);
                conn.write(minimal_response,sizeof(minimal_response));
                conn.stop();
                if(debug)
                {
                    Serial.println("response: "); Serial.println(minimal_response);
                }
                //servo_target_delay=1500;
            }
        }
        
     //   //Serial.print("pin: "); Serial.println(pin);
     //   while(steps>0)
     //   {
     //       doStep( speed,  acc);
     //       steps--;
     //   }
        //digitalWrite(SLP_PIN,LOW);
        //adc_val -= filtering*(adc_val-analogRead(ADC_PIN));
        //Serial.print("adc: "); Serial.println(uint16_t(adc_val));
        //yield();
        //esp_task_wdt_reset();
        vTaskDelay(1/portTICK_PERIOD_MS);
    }
}
void servoLoop(void* parameter)
{
    while(true)
    {
        //Serial.println("servoLoop entered");
        adc_val -= filtering*(adc_val-analogRead(ADC_PIN));
        if(servo_task_go)
        {
            digitalWrite(SLP_PIN,HIGH); // enable driver
            if(adc_val>servo_target_pos)
            {
                digitalWrite(DIR_PIN,1);
                //if(abs(servo_target_acc*10*(servo_target_pos - adc_val))/_acc_speed <= 30)
                if(abs(servo_target_pos - adc_val) <= (1.5*_acc_speed * _acc_speed) / (servo_target_acc*1000))
                {
                    doStepDecel(1000000/_STOP_DELAY_, servo_target_acc);
                }
                else
                {
                    doStep(servo_target_speed, servo_target_acc); 
                }
                if(adc_val <= servo_target_pos)
                { servo_task_go = false;}

            }
            else
            { 
                digitalWrite(DIR_PIN,0);
                //if(abs(servo_target_acc*10*(servo_target_pos - adc_val))/_acc_speed <= 30)
                if(abs(servo_target_pos - adc_val) <= (1.5*_acc_speed * _acc_speed) / (servo_target_acc*1000))
                {
                    doStepDecel(1000000/_STOP_DELAY_, servo_target_acc);
                }
                else
                {
                    doStep(servo_target_speed, servo_target_acc); 
                }
                if(adc_val >= servo_target_pos)
                { servo_task_go = false;}
            }

        }
        else
        {
            servo_target_delay = _STOP_DELAY_;
            digitalWrite(SLP_PIN,LOW); // disable driver
        }


        //esp_task_wdt_reset();
        //vTaskDelay(10/portTICK_PERIOD_MS);
        //yield();
    }
}


void setup() 
{
    pinMode(SLP_PIN,OUTPUT);
    pinMode(DIR_PIN,OUTPUT);
    pinMode(STP_PIN,OUTPUT);
    pinMode(ADC_PIN,INPUT);


    settings.begin("settings",false); // false - RW, true - RO
    //putBytes("settings", blinds, sizeof(Home_Pos));
    settings.getBytes("settings", &blinds, sizeof(blinds));
    //blinds = myPreferences.getbyte("pi");

    Serial.begin(115200);
    Serial.println("WT32-ETH01");
    Serial.print("FW: ");
    Serial.println("0");
    Serial.print("Chip Revision: ");
    Serial.println(ESP.getChipRevision());
    Serial.print("Core Count: ");
    Serial.println(ESP.getChipCores());
    Serial.print("current core: ");
    Serial.println(xPortGetCoreID() );
    //client.stop();
    Network.onEvent(onEvent);
    ETH.begin();
    server.begin(80); //port 80
    if (!MDNS.begin(_HOSTNAME_)) 
    {
        Serial.println("Error setting up MDNS responder!");
        while (1) 
        { delay(1000); }
    }
    MDNS.addService("http", "tcp", 80);
    while (!eth_connected) 
    {
        delay(100);
    }
    // OTA-----------------------------------------------------------------------
    ArduinoOTA
    .onStart([]() {
      String type;
      if (ArduinoOTA.getCommand() == U_FLASH) {
        type = "sketch";
      } else {  // U_SPIFFS
        type = "filesystem";
      }

      // NOTE: if updating SPIFFS this would be the place to unmount SPIFFS using SPIFFS.end()
      Serial.print("ArduinoOTA command: ");
      Serial.println(ArduinoOTA.getCommand());
      Serial.println("Start updating " + type);
    })
    .onEnd([]() {
      Serial.println("\nEnd");
    })
    .onProgress([](unsigned int progress, unsigned int total) {
      if (millis() - last_ota_time > 250) {
        Serial.printf("Progress: %u%%\n", (progress / (total / 100)));
        last_ota_time = millis();
      }
    })
    .onError([](ota_error_t error) {
      Serial.printf("Error[%u]: ", error);
      if (error == OTA_AUTH_ERROR) {
        Serial.println("Auth Failed");
      } else if (error == OTA_BEGIN_ERROR) {
        Serial.println("Begin Failed");
      } else if (error == OTA_CONNECT_ERROR) {
        Serial.println("Connect Failed");
      } else if (error == OTA_RECEIVE_ERROR) {
        Serial.println("Receive Failed");
      } else if (error == OTA_END_ERROR) {
        Serial.println("End Failed");
      }
    });
    ArduinoOTA.setPartitionLabel("primary");
    //Serial.print("partition table: ");
    //Serial.println(ArduinoOTA.getPartitionLabel());
    ArduinoOTA.setRebootOnSuccess(true);
    ArduinoOTA.setHostname(_HOSTNAME_);
    ArduinoOTA.begin();
    // OTA-----------------------------------------------------------------------

    //testClient("icanhazip.com", 80);
    // ADC noise reduction
    //analogSetClockDiv(16);
    //analogSetCycles(16);

// ---- SETUP Tasks
    xTaskCreatePinnedToCore(
        mainLoop,         // Task function
        "mainLoop",       // Task name
        20000,             // Stack size (bytes)
        NULL,              // Parameters
        1,                 // Priority
        &LogicTaskHandle,  // Task handle
        0                  // Core 0 (wifi core?)
    );
    xTaskCreatePinnedToCore(
        servoLoop,         // Task function
        "servoLoop",       // Task name
        6000,             // Stack size (bytes)
        NULL,              // Parameters
        10,                 // Priority
        &ServoTaskHandle,  // Task handle
        1                  // Core 1 (should be the empty core?)
    );
    //esp_task_wdt_add(ServoTaskHandle);
// \---- SETUP Tasks
}


void loop()
{
    vTaskDelay(1000/portTICK_PERIOD_MS);
}

