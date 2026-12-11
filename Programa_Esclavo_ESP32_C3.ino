/*
 * GENERADOR PWM - ESCLAVO ESP32-C3 SUPER MINI
 * Recibe por ESP-NOW los parametros del maestro ESP32-S3.
 * Salida PWM GPIO 0 | 40 kHz | resolucion 8 bits | duty 0-90 %.
 * Arduino-ESP32 core 3.x
 */
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#define PWM_PIN 0
#define PWM_FREQUENCY 40000
#define PWM_RESOLUTION 8
#define WIFI_SSID "GENERADOR_PWM"
#define WIFI_PASSWORD "PWM2026ESP32"
#define WIFI_CHANNEL 6

typedef struct __attribute__((packed)) {
  uint32_t frecuencia;
  uint8_t duty;
  uint8_t activo;
  uint32_t contador;
} DatosPWM;

portMUX_TYPE muxDatos=portMUX_INITIALIZER_UNLOCKED;
volatile bool paqueteNuevo=false;
DatosPWM datosRecibidos={PWM_FREQUENCY,0,0,0};
uint32_t ultimoContador=0;

// Callback ESP-NOW: copia el paquete; el PWM se actualiza desde loop().
void recibirESPNow(const esp_now_recv_info_t *info,const uint8_t *data,int len){
  if(len!=(int)sizeof(DatosPWM))return;
  DatosPWM temporal;memcpy(&temporal,data,sizeof(temporal));
  portENTER_CRITICAL(&muxDatos);datosRecibidos=temporal;paqueteNuevo=true;portEXIT_CRITICAL(&muxDatos);
}

void aplicarPWM(const DatosPWM &d){
  uint8_t porcentaje=d.duty;if(porcentaje>90)porcentaje=90;
  if(!d.activo||porcentaje==0){ledcWrite(PWM_PIN,0);return;}
  uint32_t valor=((uint32_t)porcentaje*255U)/100U;
  ledcWrite(PWM_PIN,valor);
}

void setup(){
  Serial.begin(115200);delay(300);Serial.println("\nESCLAVO ESP32-C3 SUPER MINI");
  if(!ledcAttach(PWM_PIN,PWM_FREQUENCY,PWM_RESOLUTION)){Serial.println("ERROR configurando PWM");while(true)delay(1000);}
  ledcWrite(PWM_PIN,0);
  WiFi.mode(WIFI_STA);WiFi.setSleep(false);
  Serial.print("Conectando al AP del maestro");
  WiFi.begin(WIFI_SSID,WIFI_PASSWORD,WIFI_CHANNEL);
  unsigned long inicio=millis();while(WiFi.status()!=WL_CONNECTED&&millis()-inicio<20000){delay(300);Serial.print('.');}
  Serial.println();if(WiFi.status()==WL_CONNECTED){Serial.print("Conectado. IP: ");Serial.println(WiFi.localIP());}else{Serial.println("No se conecto al AP; se inicia ESP-NOW de todos modos.");}
  esp_wifi_set_channel(WIFI_CHANNEL,WIFI_SECOND_CHAN_NONE);
  if(esp_now_init()!=ESP_OK){Serial.println("ERROR iniciando ESP-NOW");while(true)delay(1000);}
  esp_now_register_recv_cb(recibirESPNow);
  Serial.println("ESP-NOW listo. PWM fijo 40 kHz en GPIO 0.");
}

void loop(){
  DatosPWM copia;bool procesar=false;
  portENTER_CRITICAL(&muxDatos);if(paqueteNuevo){copia=datosRecibidos;paqueteNuevo=false;procesar=true;}portEXIT_CRITICAL(&muxDatos);
  if(procesar&&copia.contador!=ultimoContador){ultimoContador=copia.contador;if(copia.frecuencia==PWM_FREQUENCY){aplicarPWM(copia);Serial.printf("Paquete %lu | %lu Hz | duty %u%% | %s\n",(unsigned long)copia.contador,(unsigned long)copia.frecuencia,copia.duty,copia.activo?"ENCENDIDO":"APAGADO");}else{Serial.println("Paquete ignorado: frecuencia no compatible.");}}
  delay(2);
}
