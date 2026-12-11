#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <time.h>
#include <sys/time.h>
#include <stdlib.h>

// =====================================
// CONFIGURACION GENERAL
// =====================================

const char* ssid = "GENERADOR_PWM";
const char* password = "PWM2026ESP32";

#define WIFI_CHANNEL 6
#define FRECUENCIA_PWM 40000
#define MAX_HORARIOS 10

WebServer server(80);
Preferences memoria;

// =====================================
// COMUNICACION ESP-NOW
// =====================================

uint8_t broadcastAddress[] = {
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

typedef struct __attribute__((packed)) {
  uint32_t frecuencia;
  uint8_t duty;
  uint8_t activo;
  uint32_t contador;
} struct_message;

struct_message datosEnviar;

// =====================================
// VARIABLES DEL GENERADOR
// =====================================

// 0 = ENCENDIDO EN LA C3
// 1 = APAGADO EN LA C3

uint8_t dutyPWM = 50;
uint8_t estadoPWM = 1;
uint8_t modoAutomatico = 0;

uint32_t contador = 0;

bool horaSincronizada = false;

// =====================================
// ESTRUCTURA DE HORARIOS
// =====================================

struct Horario {
  uint8_t usado;
  uint8_t hora;
  uint8_t minuto;
  uint8_t duty;
  uint8_t habilitado;
};

Horario horarios[MAX_HORARIOS];

int32_t ultimoDia[MAX_HORARIOS];

// =====================================
// MEMORIA PERMANENTE
// =====================================

void guardarHorarios() {

  memoria.putBytes(
    "horarios",
    horarios,
    sizeof(horarios)
  );

  Serial.println("Horarios guardados");
}

void cargarHorarios() {

  memset(horarios, 0, sizeof(horarios));

  size_t longitud =
    memoria.getBytesLength("horarios");

  if (longitud == sizeof(horarios)) {

    memoria.getBytes(
      "horarios",
      horarios,
      sizeof(horarios)
    );
  }

  for (int i = 0; i < MAX_HORARIOS; i++) {

    ultimoDia[i] = -1;

    if (
      horarios[i].usado > 1 ||
      horarios[i].habilitado > 1 ||
      horarios[i].hora > 23 ||
      horarios[i].minuto > 59 ||
      horarios[i].duty > 90
    ) {

      memset(&horarios[i], 0, sizeof(Horario));
    }
  }
}

void cargarConfiguracion() {

  memoria.begin("generador", false);

  dutyPWM = memoria.getUChar("duty", 50);
  estadoPWM = memoria.getUChar("activo", 1);
  modoAutomatico = memoria.getUChar("automatico", 0);

  if (dutyPWM > 90) dutyPWM = 50;
  if (estadoPWM > 1) estadoPWM = 1;
  if (modoAutomatico > 1) modoAutomatico = 0;

  cargarHorarios();

  Serial.println("\nCONFIGURACION RECUPERADA");

  Serial.print("Duty Cycle: ");
  Serial.println(dutyPWM);

  Serial.print("Estado: ");
  Serial.println(estadoPWM);

  Serial.print("Modo automatico: ");
  Serial.println(modoAutomatico);
}

void guardarConfiguracion() {

  memoria.putUChar("duty", dutyPWM);
  memoria.putUChar("activo", estadoPWM);
  memoria.putUChar("automatico", modoAutomatico);

  Serial.println("Configuracion guardada");
}

// =====================================
// ENVIAR DATOS A LA ESP32-C3
// =====================================

bool enviarDatos() {

  datosEnviar.frecuencia = FRECUENCIA_PWM;
  datosEnviar.duty = dutyPWM;
  datosEnviar.activo = estadoPWM;
  datosEnviar.contador = ++contador;

  esp_err_t resultado = esp_now_send(
    broadcastAddress,
    (uint8_t*)&datosEnviar,
    sizeof(datosEnviar)
  );

  if (resultado == ESP_OK) {

    Serial.println("Datos enviados a ESP32-C3");
    return true;
  }

  Serial.println("ERROR AL ENVIAR DATOS");

  return false;
}

// =====================================
// PAGINA WEB
// =====================================

const char pagina[] PROGMEM = R"rawliteral(

<!DOCTYPE html>
<html lang="es">

<head>

<meta charset="UTF-8">

<meta name="viewport"
content="width=device-width, initial-scale=1">

<title>Generador PWM</title>

<style>

* {
  box-sizing: border-box;
}

body {
  background: #101827;
  color: white;
  font-family: Arial, sans-serif;
  margin: 0;
  padding: 18px;
}

.contenedor {
  max-width: 480px;
  margin: auto;
}

h1 {
  text-align: center;
}

.subtitulo {
  text-align: center;
  color: #9ca3af;
  font-size: 13px;
  margin-bottom: 22px;
}

.panel {
  background: #1e293b;
  padding: 20px;
  border-radius: 15px;
  margin-bottom: 17px;
}

.pestanas {
  display: flex;
  gap: 10px;
  margin-bottom: 17px;
}

button {
  border: none;
  border-radius: 9px;
  color: white;
  font-weight: bold;
  padding: 13px;
  cursor: pointer;
}

.pestanas button {
  flex: 1;
  background: #334155;
}

.pestanas button.seleccionado {
  background: #2563eb;
}

.estado {
  text-align: center;
  color: #22c55e;
  font-weight: bold;
  margin-bottom: 22px;
}

.etiqueta {
  color: #cbd5e1;
  font-size: 14px;
}

.valor {
  font-size: 36px;
  font-weight: bold;
  margin: 14px 0;
}

input[type=range] {
  width: 100%;
  accent-color: #22c55e;
  margin: 15px 0;
}

input[type=time],
input[type=number] {
  width: 100%;
  padding: 12px;
  margin: 8px 0 15px;
  border: none;
  border-radius: 8px;
  background: #334155;
  color: white;
  font-size: 16px;
}

.limites {
  display: flex;
  justify-content: space-between;
  color: #94a3b8;
  font-size: 12px;
}

.botones {
  display: flex;
  gap: 10px;
  margin-top: 22px;
}

.botones button {
  flex: 1;
}

.encender {
  background: #16a34a;
}

.apagar {
  background: #dc2626;
}

.sincronizar {
  background: #2563eb;
  width: 100%;
  margin-top: 14px;
}

.agregar {
  background: #16a34a;
  width: 100%;
}

.eliminar {
  background: #dc2626;
  padding: 9px;
}

.editar {
  background: #2563eb;
  padding: 9px;
}

.horario {
  background: #334155;
  padding: 13px;
  border-radius: 10px;
  margin-top: 12px;
}

.horarioLinea {
  display: flex;
  justify-content: space-between;
  align-items: center;
  gap: 8px;
}

.horarioBotones {
  display: flex;
  gap: 6px;
}

.info {
  display: flex;
  justify-content: space-between;
  margin-top: 15px;
  color: #cbd5e1;
  font-size: 14px;
}

#mensaje {
  text-align: center;
  margin-top: 17px;
  color: #22c55e;
  font-size: 13px;
}

#hora {
  text-align: center;
  color: #cbd5e1;
  margin-top: 13px;
}

.oculto {
  display: none;
}

.nota {
  color: #94a3b8;
  font-size: 12px;
  line-height: 1.5;
}

</style>

</head>

<body>

<div class="contenedor">

<h1>GENERADOR PWM</h1>

<div class="subtitulo">
CONTROL LOCAL ESP32
</div>

<div class="pestanas">

<button id="btnManual"
class="seleccionado"
onclick="cambiarModo(0)">
MANUAL
</button>

<button id="btnAuto"
onclick="cambiarModo(1)">
AUTOMATICO
</button>

</div>

<div id="panelManual" class="panel">

<div class="estado" id="estado">
● SISTEMA APAGADO
</div>

<div class="etiqueta">
Frecuencia fija
</div>

<div class="valor">
40 kHz
</div>

<hr style="border-color:#334155">

<br>

<div class="etiqueta">
Duty Cycle
</div>

<div class="valor">
<span id="dutyTexto">50</span> %
</div>

<input
type="range"
id="duty"
min="0"
max="90"
step="1"
value="40"
oninput="mostrarValor(this.value)"
>

<div class="limites">
<span>90 %</span>
<span>0 %</span>
</div>

<div class="botones">

<button class="encender"
onclick="potencia(1)">
ENCENDER
</button>

<button class="apagar"
onclick="potencia(0)">
APAGAR
</button>

</div>

</div>

<div id="panelAutomatico" class="panel oculto">

<strong>PROGRAMACION DIARIA</strong>

<p class="nota">
Agrega los horarios en los que deseas modificar
automaticamente el Duty Cycle.

Un Duty Cycle de 0% apagara el generador.
Los valores mayores a 0% encenderan la salida.
</p>

<div class="etiqueta">
Hora de ejecucion
</div>

<input type="time" id="horaPrograma" value="08:00">

<div class="etiqueta">
Duty Cycle programado (%)
</div>

<input
type="number"
id="dutyPrograma"
min="0"
max="90"
value="50"
>

<button class="agregar" onclick="guardarHorario()">
GUARDAR HORARIO
</button>

<div id="listaHorarios"></div>

</div>

<div class="panel">

<strong>RELOJ DEL GENERADOR</strong>

<div id="hora">
Hora todavia no sincronizada
</div>

<button class="sincronizar"
onclick="sincronizarReloj()">
SINCRONIZAR HORA
</button>

<p class="nota">
Sincroniza la hora desde tu computadora.
Despues de reiniciar la ESP32 Mega deberas
sincronizar nuevamente el reloj.
</p>

</div>

<div class="panel">

<strong>INFORMACION DEL GENERADOR</strong>

<div class="info">
<span>Frecuencia</span>
<strong>40 kHz</strong>
</div>

<div class="info">
<span>Resolucion</span>
<strong>8 bits</strong>
</div>

<div class="info">
<span>Salida</span>
<strong>GPIO 0</strong>
</div>

<div class="info">
<span>Memoria</span>
<strong>NVS</strong>
</div>

<div class="info">
<span>Modo</span>
<strong id="textoModo">MANUAL</strong>
</div>

</div>

<div id="mensaje">
Sistema preparado
</div>

</div>

<script>

let temporizador;
let indiceEdicion = -1;

const controlDuty = document.getElementById("duty");

async function cambiarModo(modo) {

  try {

    const respuesta = await fetch(
      "/api/mode?auto=" + modo
    );

    if (!respuesta.ok) throw new Error();

    mostrarModo(modo);

    document.getElementById("mensaje").innerText =
      modo ? "Modo automatico activado" :
             "Modo manual activado";

    cargarHorarios();

  } catch(error) {

    document.getElementById("mensaje").innerText =
      "Error al cambiar de modo";

  }
}

function mostrarModo(modo) {

  document.getElementById("panelManual").classList.toggle(
    "oculto", modo === 1
  );

  document.getElementById("panelAutomatico").classList.toggle(
    "oculto", modo === 0
  );

  document.getElementById("btnManual").classList.toggle(
    "seleccionado", modo === 0
  );

  document.getElementById("btnAuto").classList.toggle(
    "seleccionado", modo === 1
  );

  document.getElementById("textoModo").innerText =
    modo ? "AUTOMATICO" : "MANUAL";
}

function mostrarValor(valor) {

  const dutyReal = 90 - Number(valor);

  document.getElementById("dutyTexto").innerText =
    dutyReal;

  clearTimeout(temporizador);

  temporizador = setTimeout(actualizar, 300);
}

async function actualizar() {

  const d = 90 - Number(controlDuty.value);

  document.getElementById("mensaje").innerText =
    "Enviando configuracion...";

  try {

    const respuesta = await fetch(
      "/api/set?duty=" + d
    );

    if (!respuesta.ok) throw new Error();

    document.getElementById("mensaje").innerText =
      "Duty Cycle guardado correctamente";

  } catch(error) {

    document.getElementById("mensaje").innerText =
      "Error de comunicacion";

  }
}

async function potencia(estado) {

  const estadoInvertido = estado ? 0 : 1;

  try {

    const respuesta = await fetch(
      "/api/power?state=" + estadoInvertido
    );

    if (!respuesta.ok) throw new Error();

    document.getElementById("estado").innerText =
      estado ? "● SISTEMA ENCENDIDO" :
               "● SISTEMA APAGADO";

    document.getElementById("estado").style.color =
      estado ? "#22c55e" : "#ef4444";

    document.getElementById("mensaje").innerText =
      "Estado actualizado";

  } catch(error) {

    document.getElementById("mensaje").innerText =
      "Error de comunicacion";

  }
}

async function sincronizarReloj() {

  const ahora = new Date();

  const horaLocal = Math.floor(
    Date.UTC(
      ahora.getFullYear(),
      ahora.getMonth(),
      ahora.getDate(),
      ahora.getHours(),
      ahora.getMinutes(),
      ahora.getSeconds()
    ) / 1000
  );

  document.getElementById("hora").innerText =
    "Sincronizando...";

  try {

    const respuesta = await fetch(
      "/api/time?hora=" + horaLocal
    );

    if (!respuesta.ok) throw new Error();

    document.getElementById("hora").innerText =
      "Hora sincronizada: " +
      ahora.toLocaleTimeString();

    document.getElementById("mensaje").innerText =
      "Reloj actualizado correctamente";

  } catch(error) {

    document.getElementById("hora").innerText =
      "Error al sincronizar";

  }
}

async function guardarHorario() {

  const hora = document.getElementById("horaPrograma").value;

  const duty = Number(
    document.getElementById("dutyPrograma").value
  );

  if (!hora) {
    alert("Selecciona una hora");
    return;
  }

  if (!Number.isInteger(duty) || duty < 0 || duty > 90) {
    alert("El Duty Cycle debe estar entre 0 y 90");
    return;
  }

  const partes = hora.split(":");

  const h = partes[0];
  const m = partes[1];

  try {

    const respuesta = await fetch(
      "/api/schedule/save?idx=" + indiceEdicion +
      "&hora=" + h +
      "&minuto=" + m +
      "&duty=" + duty
    );

    if (!respuesta.ok) {

      const error = await respuesta.text();
      throw new Error(error);

    }

    indiceEdicion = -1;

    document.getElementById("horaPrograma").value = "08:00";
    document.getElementById("dutyPrograma").value = 50;

    document.getElementById("mensaje").innerText =
      "Horario guardado correctamente";

    cargarHorarios();

  } catch(error) {

    alert(error.message || "Error al guardar horario");

  }
}

async function cargarHorarios() {

  try {

    const respuesta = await fetch("/api/schedules");

    if (!respuesta.ok) throw new Error();

    const lista = await respuesta.json();

    const contenedor =
      document.getElementById("listaHorarios");

    contenedor.innerHTML = "";

    if (lista.length === 0) {

      contenedor.innerHTML =
        "<p class='nota'>No hay horarios programados</p>";

      return;

    }

    lista.forEach((h) => {

      const div = document.createElement("div");
      div.className = "horario";

      const linea = document.createElement("div");
      linea.className = "horarioLinea";

      const descripcion = document.createElement("div");

      const horaTexto =
        String(h.hora).padStart(2, "0") + ":" +
        String(h.minuto).padStart(2, "0");

      descripcion.innerHTML =
        "<strong>" + horaTexto + "</strong><br>" +
        "<span class='nota'>Duty: " + h.duty +
        "% | " + (h.habilitado ? "Habilitado" : "Deshabilitado") +
        "</span>";

      const botones = document.createElement("div");
      botones.className = "horarioBotones";

      const botonEditar = document.createElement("button");
      botonEditar.className = "editar";
      botonEditar.innerText = "EDITAR";
      botonEditar.onclick = () => editarHorario(h);

      const botonEstado = document.createElement("button");
      botonEstado.className = "editar";
      botonEstado.innerText = h.habilitado ? "ON" : "OFF";
      botonEstado.onclick = () =>
        cambiarEstadoHorario(h.idx, !h.habilitado);

      const botonEliminar = document.createElement("button");
      botonEliminar.className = "eliminar";
      botonEliminar.innerText = "X";
      botonEliminar.onclick = () => eliminarHorario(h.idx);

      botones.appendChild(botonEditar);
      botones.appendChild(botonEstado);
      botones.appendChild(botonEliminar);

      linea.appendChild(descripcion);
      linea.appendChild(botones);

      div.appendChild(linea);
      contenedor.appendChild(div);

    });

  } catch(error) {

    document.getElementById("mensaje").innerText =
      "No se pudieron cargar los horarios";

  }
}

function editarHorario(h) {

  indiceEdicion = h.idx;

  document.getElementById("horaPrograma").value =
    String(h.hora).padStart(2, "0") + ":" +
    String(h.minuto).padStart(2, "0");

  document.getElementById("dutyPrograma").value =
    h.duty;

  document.getElementById("mensaje").innerText =
    "Editando horario seleccionado";

  window.scrollTo({
    top: document.getElementById("panelAutomatico").offsetTop,
    behavior: "smooth"
  });
}

async function cambiarEstadoHorario(idx, habilitado) {

  try {

    const respuesta = await fetch(
      "/api/schedule/toggle?idx=" + idx +
      "&enabled=" + (habilitado ? 1 : 0)
    );

    if (!respuesta.ok) throw new Error();

    cargarHorarios();

  } catch(error) {

    alert("No se pudo cambiar el horario");

  }
}

async function eliminarHorario(idx) {

  if (!confirm("¿Eliminar este horario?")) return;

  try {

    const respuesta = await fetch(
      "/api/schedule/delete?idx=" + idx
    );

    if (!respuesta.ok) throw new Error();

    cargarHorarios();

    document.getElementById("mensaje").innerText =
      "Horario eliminado";

  } catch(error) {

    alert("No se pudo eliminar el horario");

  }
}

async function cargarEstado() {

  try {

    const respuesta = await fetch("/api/status");

    if (!respuesta.ok) throw new Error();

    const datos = await respuesta.json();

    controlDuty.value = 90 - Number(datos.duty);

    document.getElementById("dutyTexto").innerText =
      datos.duty;

    const estadoVisual = datos.activo ? 0 : 1;

    document.getElementById("estado").innerText =
      estadoVisual ? "● SISTEMA ENCENDIDO" :
                     "● SISTEMA APAGADO";

    document.getElementById("estado").style.color =
      estadoVisual ? "#22c55e" : "#ef4444";

    mostrarModo(Number(datos.automatico));

    document.getElementById("hora").innerText =
      datos.horaOK ? "Reloj sincronizado" :
                     "Hora todavia no sincronizada";

    cargarHorarios();

  } catch(error) {

    document.getElementById("mensaje").innerText =
      "No se pudo recuperar la configuracion";

  }
}

window.onload = cargarEstado;

</script>

</body>
</html>

)rawliteral";

// =====================================
// PAGINA PRINCIPAL
// =====================================

void paginaPrincipal() {
  server.send_P(200, "text/html", pagina);
}

// =====================================
// MODIFICAR DUTY CYCLE MANUAL
// =====================================

void configurarPWM() {

  if (!server.hasArg("duty")) {
    server.send(400, "text/plain", "Falta duty");
    return;
  }

  int nuevoDuty = server.arg("duty").toInt();

  if (nuevoDuty < 0 || nuevoDuty > 90) {
    server.send(400, "text/plain", "Valor invalido");
    return;
  }

  modoAutomatico = 0;
  dutyPWM = nuevoDuty;

  guardarConfiguracion();

  if (enviarDatos()) {
    server.send(200, "text/plain", "OK");
  } else {
    server.send(500, "text/plain", "Error ESP-NOW");
  }
}

// =====================================
// ENCENDER Y APAGAR
// =====================================

void controlarPotencia() {

  if (!server.hasArg("state")) {
    server.send(400, "text/plain", "Falta estado");
    return;
  }

  int valor = server.arg("state").toInt();

  if (valor != 0 && valor != 1) {
    server.send(400, "text/plain", "Estado invalido");
    return;
  }

  modoAutomatico = 0;
  estadoPWM = valor;

  guardarConfiguracion();

  if (enviarDatos()) {
    server.send(200, "text/plain", "OK");
  } else {
    server.send(500, "text/plain", "Error ESP-NOW");
  }
}

// =====================================
// CAMBIAR MODO
// =====================================

void cambiarModo() {

  if (!server.hasArg("auto")) {
    server.send(400, "text/plain", "Falta modo");
    return;
  }

  int valor = server.arg("auto").toInt();

  if (valor != 0 && valor != 1) {
    server.send(400, "text/plain", "Modo invalido");
    return;
  }

  modoAutomatico = valor;

  guardarConfiguracion();

  server.send(200, "text/plain", "OK");
}

// =====================================
// CONSULTAR ESTADO
// =====================================

void consultarEstado() {

  String respuesta = "{";

  respuesta += "\"frecuencia\":40000,";

  respuesta += "\"duty\":";
  respuesta += String(dutyPWM);

  respuesta += ",\"activo\":";
  respuesta += String(estadoPWM);

  respuesta += ",\"automatico\":";
  respuesta += String(modoAutomatico);

  respuesta += ",\"horaOK\":";
  respuesta += String(horaSincronizada ? 1 : 0);

  respuesta += "}";

  server.send(200, "application/json", respuesta);
}

// =====================================
// CONSULTAR HORARIOS
// =====================================

void consultarHorarios() {

  String respuesta = "[";

  bool primero = true;

  for (int i = 0; i < MAX_HORARIOS; i++) {

    if (!horarios[i].usado) continue;

    if (!primero) respuesta += ",";

    primero = false;

    respuesta += "{";

    respuesta += "\"idx\":";
    respuesta += String(i);

    respuesta += ",\"hora\":";
    respuesta += String(horarios[i].hora);

    respuesta += ",\"minuto\":";
    respuesta += String(horarios[i].minuto);

    respuesta += ",\"duty\":";
    respuesta += String(horarios[i].duty);

    respuesta += ",\"habilitado\":";
    respuesta += String(horarios[i].habilitado);

    respuesta += "}";
  }

  respuesta += "]";

  server.send(200, "application/json", respuesta);
}

// =====================================
// GUARDAR O MODIFICAR HORARIO
// =====================================

void guardarHorarioWeb() {

  if (
    !server.hasArg("idx") ||
    !server.hasArg("hora") ||
    !server.hasArg("minuto") ||
    !server.hasArg("duty")
  ) {
    server.send(400, "text/plain", "Faltan parametros");
    return;
  }

  int idx = server.arg("idx").toInt();
  int hora = server.arg("hora").toInt();
  int minuto = server.arg("minuto").toInt();
  int duty = server.arg("duty").toInt();

  if (
    hora < 0 || hora > 23 ||
    minuto < 0 || minuto > 59 ||
    duty < 0 || duty > 90 ||
    idx < -1 || idx >= MAX_HORARIOS
  ) {
    server.send(400, "text/plain", "Valores invalidos");
    return;
  }

  if (idx == -1) {

    for (int i = 0; i < MAX_HORARIOS; i++) {

      if (!horarios[i].usado) {
        idx = i;
        break;
      }
    }
  }

  if (idx < 0 || idx >= MAX_HORARIOS) {
    server.send(400, "text/plain", "No hay espacios disponibles");
    return;
  }

  horarios[idx].usado = 1;
  horarios[idx].hora = hora;
  horarios[idx].minuto = minuto;
  horarios[idx].duty = duty;
  horarios[idx].habilitado = 1;

  ultimoDia[idx] = -1;

  guardarHorarios();

  server.send(200, "text/plain", "Horario guardado");

  Serial.printf(
    "Horario %d guardado: %02d:%02d - Duty %d%%\n",
    idx, hora, minuto, duty
  );
}

// =====================================
// ACTIVAR O DESACTIVAR HORARIO
// =====================================

void cambiarEstadoHorario() {

  if (
    !server.hasArg("idx") ||
    !server.hasArg("enabled")
  ) {
    server.send(400, "text/plain", "Faltan parametros");
    return;
  }

  int idx = server.arg("idx").toInt();
  int enabled = server.arg("enabled").toInt();

  if (
    idx < 0 || idx >= MAX_HORARIOS ||
    (enabled != 0 && enabled != 1) ||
    !horarios[idx].usado
  ) {
    server.send(400, "text/plain", "Datos invalidos");
    return;
  }

  horarios[idx].habilitado = enabled;

  guardarHorarios();

  server.send(200, "text/plain", "OK");
}

// =====================================
// ELIMINAR HORARIO
// =====================================

void eliminarHorario() {

  if (!server.hasArg("idx")) {
    server.send(400, "text/plain", "Falta indice");
    return;
  }

  int idx = server.arg("idx").toInt();

  if (
    idx < 0 || idx >= MAX_HORARIOS ||
    !horarios[idx].usado
  ) {
    server.send(400, "text/plain", "Indice invalido");
    return;
  }

  memset(&horarios[idx], 0, sizeof(Horario));

  ultimoDia[idx] = -1;

  guardarHorarios();

  server.send(200, "text/plain", "Horario eliminado");
}

// =====================================
// SINCRONIZAR RELOJ
// =====================================

void sincronizarHora() {

  if (!server.hasArg("hora")) {
    server.send(400, "text/plain", "Falta hora");
    return;
  }

  long long hora = atoll(
    server.arg("hora").c_str()
  );

  if (
    hora < 1704067200LL ||
    hora > 2082758400LL
  ) {
    server.send(400, "text/plain", "Hora invalida");
    return;
  }

  struct timeval tv;

  tv.tv_sec = (time_t)hora;
  tv.tv_usec = 0;

  setenv("TZ", "UTC0", 1);
  tzset();

  if (settimeofday(&tv, nullptr) == 0) {

    horaSincronizada = true;

    for (int i = 0; i < MAX_HORARIOS; i++) {
      ultimoDia[i] = -1;
    }

    server.send(200, "text/plain", "Hora sincronizada");

    Serial.println("RELOJ SINCRONIZADO");

    struct tm tiempo;

    if (getLocalTime(&tiempo)) {

      Serial.printf(
        "Hora: %02d:%02d:%02d\n",
        tiempo.tm_hour,
        tiempo.tm_min,
        tiempo.tm_sec
      );
    }

  } else {

    server.send(500, "text/plain", "Error al ajustar reloj");
  }
}

// =====================================
// EJECUTAR HORARIOS AUTOMATICOS
// =====================================

void ejecutarHorarios() {

  if (!modoAutomatico || !horaSincronizada) {
    return;
  }

  struct tm tiempo;

  if (!getLocalTime(&tiempo, 10)) {
    return;
  }

  int32_t diaActual =
    (int32_t)(tiempo.tm_year + 1900) * 366 +
    tiempo.tm_yday;

  for (int i = 0; i < MAX_HORARIOS; i++) {

    if (
      !horarios[i].usado ||
      !horarios[i].habilitado
    ) {
      continue;
    }

    if (
      tiempo.tm_hour == horarios[i].hora &&
      tiempo.tm_min == horarios[i].minuto &&
      ultimoDia[i] != diaActual
    ) {

      uint8_t dutyAnterior = dutyPWM;
      uint8_t estadoAnterior = estadoPWM;

      dutyPWM = horarios[i].duty;

      // C3:
      // activo = 0: ENCENDIDO
      // activo = 1: APAGADO

      if (dutyPWM == 0) {
        estadoPWM = 1;
      } else {
        estadoPWM = 0;
      }

      Serial.println();
      Serial.println("HORARIO AUTOMATICO EJECUTADO");

      Serial.printf(
        "Hora: %02d:%02d\n",
        horarios[i].hora,
        horarios[i].minuto
      );

      Serial.printf(
        "Duty Cycle: %u %%\n",
        dutyPWM
      );

      if (enviarDatos()) {

        ultimoDia[i] = diaActual;

        guardarConfiguracion();

        Serial.println("PROGRAMACION APLICADA");

      } else {

        dutyPWM = dutyAnterior;
        estadoPWM = estadoAnterior;

        Serial.println("SE REINTENTARA EL ENVIO");
      }
    }
  }
}

// =====================================
// CONFIGURAR SERVIDOR
// =====================================

void configurarServidor() {

  server.on("/", HTTP_GET, paginaPrincipal);

  server.on("/api/set", HTTP_GET, configurarPWM);

  server.on("/api/power", HTTP_GET, controlarPotencia);

  server.on("/api/mode", HTTP_GET, cambiarModo);

  server.on("/api/status", HTTP_GET, consultarEstado);

  server.on("/api/time", HTTP_GET, sincronizarHora);

  server.on("/api/schedules", HTTP_GET, consultarHorarios);

  server.on(
    "/api/schedule/save",
    HTTP_GET,
    guardarHorarioWeb
  );

  server.on(
    "/api/schedule/toggle",
    HTTP_GET,
    cambiarEstadoHorario
  );

  server.on(
    "/api/schedule/delete",
    HTTP_GET,
    eliminarHorario
  );

  server.begin();

  Serial.println("SERVIDOR WEB INICIADO");
}

// =====================================
// SETUP
// =====================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println(" GENERADOR PWM 40 kHz");
  Serial.println(" ESP32-S3");
  Serial.println("================================");

  setenv("TZ", "UTC0", 1);
  tzset();

  cargarConfiguracion();

  // WIFI

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);

  bool apIniciado = WiFi.softAP(
    ssid,
    password,
    WIFI_CHANNEL
  );

  if (!apIniciado) {

    Serial.println("ERROR AL INICIAR WIFI");

    while (true) {
      delay(1000);
    }
  }

  Serial.println("PUNTO DE ACCESO INICIADO");

  Serial.print("Red: ");
  Serial.println(ssid);

  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  // ESP-NOW

  if (esp_now_init() != ESP_OK) {

    Serial.println("ERROR ESP-NOW");

    while (true) {
      delay(1000);
    }
  }

  esp_now_peer_info_t peerInfo = {};

  memcpy(
    peerInfo.peer_addr,
    broadcastAddress,
    6
  );

  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.ifidx = WIFI_IF_STA;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {

    Serial.println("ERROR AL AGREGAR RECEPTOR");

    while (true) {
      delay(1000);
    }
  }

  Serial.println("ESP-NOW INICIADO");

  // SERVIDOR

  configurarServidor();

  // ENVIO INICIAL

  enviarDatos();

  Serial.println();
  Serial.println("SISTEMA LISTO");
  Serial.println("Conectate a GENERADOR_PWM");
  Serial.println("Direccion: http://192.168.4.1");
}

// =====================================
// LOOP
// =====================================

void loop() {

  server.handleClient();

  ejecutarHorarios();

  delay(5);
}