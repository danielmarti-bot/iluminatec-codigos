
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <math.h>

// =====================================================
// CONFIGURACION GENERAL
// =====================================================

#define PWM_PIN 0
#define PWM_RESOLUTION 8
#define WIFI_CHANNEL 6

// Tiempos de transicion en milisegundos
#define TIEMPO_ARRANQUE 5000
#define TIEMPO_APAGADO  5000
#define TIEMPO_CAMBIO_DUTY 800

// =====================================================
// VARIABLES PWM
// =====================================================

uint32_t frecuenciaPWM = 10000;
int dutyPWM = 50;

// El valor 255 mantiene GPIO 0 en nivel alto.
// Por la inversion del IR2109, esto apaga la salida LO.

float valorPWMActual = 255.0;
int valorPWMDestino = 255;

float velocidadPWM = 0.0;

bool pwmActivo = false;

uint32_t ultimoTiempoPWM = 0;

// =====================================================
// ESTRUCTURA DE DATOS RECIBIDOS DE LA ESP32 MEGA
// =====================================================

typedef struct __attribute__((packed)) {
  uint32_t frecuencia;
  uint8_t duty;
  uint8_t activo;
  uint32_t contador;
} struct_message;

struct_message datosRecibidos;
struct_message datosPendientes;

volatile bool nuevosDatos = false;

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// =====================================================
// RECEPCION ESP-NOW
// =====================================================

void recibirDatos(const esp_now_recv_info_t *info,
                  const uint8_t *incomingData,
                  int len) {

  if (len != sizeof(struct_message)) {
    return;
  }

  portENTER_CRITICAL(&mux);

  memcpy(&datosPendientes,
         incomingData,
         sizeof(datosPendientes));

  nuevosDatos = true;

  portEXIT_CRITICAL(&mux);
}

// =====================================================
// CALCULO DEL PWM DE DESTINO
// =====================================================

int calcularDestinoPWM(int duty) {

  duty = constrain(duty, 0, 90);

  int destino = map(duty, 0, 90, 26, 255);

  return constrain(destino, 0, 255);
}

// =====================================================
// CONFIGURAR TRANSICION PROGRESIVA
// =====================================================

void configurarTransicion(int nuevoDestino,
                          uint32_t tiempoTransicion) {

  valorPWMDestino = nuevoDestino;

  float diferencia = fabsf(
    (float)valorPWMDestino - valorPWMActual
  );

  if (diferencia <= 0.0f) {
    velocidadPWM = 0.0f;
    valorPWMActual = valorPWMDestino;
    ledcWrite(PWM_PIN, valorPWMDestino);
    return;
  }

  velocidadPWM = diferencia / tiempoTransicion;
}

// =====================================================
// PROCESAR CONFIGURACION RECIBIDA
// =====================================================

void procesarDatos() {

  bool estadoAnterior = pwmActivo;

  // La Mega conserva su inversion actual.
  // activo = 0 significa encender en esta C3.
  bool nuevoEstado = (datosRecibidos.activo == 0);

  // Actualizar frecuencia solamente si cambia.
  if (datosRecibidos.frecuencia != frecuenciaPWM) {

    uint32_t frecuenciaReal = ledcChangeFrequency(
      PWM_PIN,
      datosRecibidos.frecuencia,
      PWM_RESOLUTION
    );

    if (frecuenciaReal != 0) {
      frecuenciaPWM = datosRecibidos.frecuencia;
    } else {
      Serial.println("ERROR AL CAMBIAR FRECUENCIA");
    }
  }

  dutyPWM = datosRecibidos.duty;

  // ---------------------------------------------------
  // CAMBIO DE APAGADO A ENCENDIDO
  // ---------------------------------------------------

  if (!estadoAnterior && nuevoEstado) {

    pwmActivo = true;

    int destino = calcularDestinoPWM(dutyPWM);

    configurarTransicion(
      destino,
      TIEMPO_ARRANQUE
    );

    Serial.println("ENCENDIDO: ARRANQUE SUAVE DE 5 SEGUNDOS");
  }

  // ---------------------------------------------------
  // CAMBIO DE ENCENDIDO A APAGADO
  // ---------------------------------------------------

  else if (estadoAnterior && !nuevoEstado) {

    pwmActivo = false;

    configurarTransicion(
      255,
      TIEMPO_APAGADO
    );

    Serial.println("APAGADO: TRANSICION SUAVE DE 5 SEGUNDOS");
  }

  // ---------------------------------------------------
  // CAMBIO DE DUTY CON PWM ACTIVO
  // ---------------------------------------------------

  else if (nuevoEstado) {

    pwmActivo = true;

    int nuevoDestino = calcularDestinoPWM(dutyPWM);

    // Solo iniciar una nueva transicion si cambia
    // realmente el destino.
    if (nuevoDestino != valorPWMDestino) {

      configurarTransicion(
        nuevoDestino,
        TIEMPO_CAMBIO_DUTY
      );

      Serial.println("CAMBIO DE DUTY PROGRESIVO");
    }
  }

  // ---------------------------------------------------
  // SI CONTINUA APAGADO
  // ---------------------------------------------------

  else {

    pwmActivo = false;

    // No reiniciar la rampa de apagado.
    // El PWM continúa hasta llegar a 255.
  }

  Serial.print("Frecuencia: ");
  Serial.print(frecuenciaPWM);
  Serial.println(" Hz");

  Serial.print("Duty recibido: ");
  Serial.print(dutyPWM);
  Serial.println(" %");
}

// =====================================================
// EJECUTAR TRANSICION PWM
// =====================================================

void ejecutarPWM() {

  uint32_t tiempoActual = millis();

  uint32_t tiempoTranscurrido =
    tiempoActual - ultimoTiempoPWM;

  ultimoTiempoPWM = tiempoActual;

  if (tiempoTranscurrido == 0) {
    return;
  }

  // Si ya alcanzó el destino, no hacer más cálculos.
  if (valorPWMActual == valorPWMDestino) {
    return;
  }

  float incremento =
    velocidadPWM * tiempoTranscurrido;

  // ---------------------------------------------------
  // AUMENTAR O DISMINUIR PROGRESIVAMENTE
  // ---------------------------------------------------

  if (valorPWMActual < valorPWMDestino) {

    valorPWMActual += incremento;

    if (valorPWMActual >= valorPWMDestino) {
      valorPWMActual = valorPWMDestino;
    }
  }

  else {

    valorPWMActual -= incremento;

    if (valorPWMActual <= valorPWMDestino) {
      valorPWMActual = valorPWMDestino;
    }
  }

  // Aplicar el nuevo valor PWM.
  int salidaPWM = (int)(valorPWMActual + 0.5f);

  salidaPWM = constrain(salidaPWM, 0, 255);

  ledcWrite(PWM_PIN, salidaPWM);

  // Al terminar el apagado, asegurar nivel alto.
  if (!pwmActivo && valorPWMActual >= 255.0f) {

    valorPWMActual = 255.0f;
    valorPWMDestino = 255;
    velocidadPWM = 0.0f;

    ledcWrite(PWM_PIN, 255);

    Serial.println("PWM COMPLETAMENTE APAGADO");
  }

  // Al terminar el arranque o cambio de duty.
  if (valorPWMActual == valorPWMDestino) {
    velocidadPWM = 0.0f;
  }
}

// =====================================================
// CONFIGURACION INICIAL
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(1500);

  Serial.println();
  Serial.println("================================");
  Serial.println(" ESP32-C3 GENERADOR PWM");
  Serial.println(" ARRANQUE Y APAGADO SUAVE");
  Serial.println("================================");

  // ---------------------------------------------------
  // CONFIGURAR PWM
  // ---------------------------------------------------

  if (!ledcAttach(
        PWM_PIN,
        frecuenciaPWM,
        PWM_RESOLUTION
      )) {

    Serial.println("ERROR AL CONFIGURAR PWM");

    while (true) {
      delay(1000);
    }
  }

  // Comenzar con la salida apagada.
  valorPWMActual = 255.0f;
  valorPWMDestino = 255;
  velocidadPWM = 0.0f;

  ledcWrite(PWM_PIN, 255);

  ultimoTiempoPWM = millis();

  Serial.println("PWM CONFIGURADO");
  Serial.println("SALIDA INICIAL APAGADA");

  // ---------------------------------------------------
  // CONFIGURAR WIFI
  // ---------------------------------------------------

  WiFi.mode(WIFI_STA);

  WiFi.setSleep(false);

  esp_wifi_set_channel(
    WIFI_CHANNEL,
    WIFI_SECOND_CHAN_NONE
  );

  Serial.print("MAC ESP32-C3: ");
  Serial.println(WiFi.macAddress());

  // ---------------------------------------------------
  // INICIAR ESP-NOW
  // ---------------------------------------------------

  if (esp_now_init() != ESP_OK) {

    Serial.println("ERROR AL INICIAR ESP-NOW");

    while (true) {
      delay(1000);
    }
  }

  esp_now_register_recv_cb(recibirDatos);

  Serial.println("ESP-NOW INICIADO");
  Serial.println("ESPERANDO DATOS DE ESP32 MEGA");
}

// =====================================================
// PROGRAMA PRINCIPAL
// =====================================================

void loop() {

  // ---------------------------------------------------
  // PROCESAR NUEVOS DATOS
  // ---------------------------------------------------

  if (nuevosDatos) {

    portENTER_CRITICAL(&mux);

    memcpy(
      &datosRecibidos,
      &datosPendientes,
      sizeof(datosRecibidos)
    );

    nuevosDatos = false;

    portEXIT_CRITICAL(&mux);

    // Validar los datos recibidos.
    if (
      datosRecibidos.frecuencia >= 1000 &&
      datosRecibidos.frecuencia <= 40000 &&
      datosRecibidos.duty <= 90 &&
      datosRecibidos.activo <= 1
    ) {

      procesarDatos();
    }
  }

  // ---------------------------------------------------
  // EJECUTAR PWM PROGRESIVO
  // ---------------------------------------------------

  ejecutarPWM();

  delay(2);
}
