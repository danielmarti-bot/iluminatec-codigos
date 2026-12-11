/*
 * GENERADOR PWM - MAESTRO ESP32-S3
 * Red local: GENERADOR_PWM | IP: 192.168.4.1
 * PWM remoto: 40 kHz, 8 bits, duty 0-90 % en ESP32-C3 GPIO 0.
 * Arduino-ESP32 core 3.x
 */
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <time.h>
#include <sys/time.h>

#define WIFI_SSID "GENERADOR_PWM"
#define WIFI_PASSWORD "PWM2026ESP32"
#define WIFI_CHANNEL 6
#define PWM_FREQUENCY 40000UL
#define MAX_HORARIOS 10
#define SEND_INTERVAL 500

WebServer server(80);
Preferences prefs;

// Esta estructura debe ser identica en maestro y esclavo.
typedef struct __attribute__((packed)) {
  uint32_t frecuencia;
  uint8_t duty;
  uint8_t activo;
  uint32_t contador;
} DatosPWM;

struct Horario {
  uint8_t hora;
  uint8_t minuto;
  uint8_t duty;
  uint8_t ocupado;
  uint8_t habilitado;
  int16_t ultimoDia;
};

Horario horarios[MAX_HORARIOS];
uint8_t dutyActual = 50;
bool sistemaActivo = true;
bool modoAutomatico = false;
bool horaSincronizada = false;
uint32_t contador = 0;
unsigned long ultimoEnvio = 0;

const uint8_t broadcastAddress[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

const char PAGINA[] PROGMEM = R"HTML(
<!doctype html><html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Generador PWM</title>
<style>
body{margin:0;padding:18px;background:#111827;color:#f9fafb;font-family:Arial}main{max-width:650px;margin:auto}h1{text-align:center}.panel{background:#1f2937;border:1px solid #374151;border-radius:12px;padding:16px;margin:14px 0}.dato{color:#cbd5e1;line-height:1.8}.valor{text-align:center;font-size:38px;font-weight:bold;margin:12px}input,button{padding:11px;border:0;border-radius:8px;margin:4px;font-size:15px}input[type=range]{width:96%;accent-color:#3b82f6}button{background:#2563eb;color:white;font-weight:bold;cursor:pointer}.verde{background:#15803d}.rojo{background:#b91c1c}.gris{background:#4b5563}.fila{display:flex;flex-wrap:wrap}.fila button{flex:1}.item{padding:10px 0;border-bottom:1px solid #475569}small{color:#cbd5e1}
</style></head><body><main><h1>GENERADOR PWM</h1>
<section class="panel"><h3>Estado del sistema</h3><div class="dato">Frecuencia: 40 kHz<br>Resolucion: 8 bits<br>Salida: GPIO 0 de ESP32-C3<br>Red: GENERADOR_PWM<br>IP: 192.168.4.1</div><p>Estado: <b id="estado">--</b></p><p>Modo: <b id="modo">--</b></p><p>Duty: <b id="dutyEstado">--</b></p><p>Hora sincronizada: <b id="horaEstado">--</b></p></section>
<section class="panel"><h3>Control manual</h3><div class="valor"><span id="valor">50</span>%</div><input id="duty" type="range" min="0" max="90" value="50" oninput="valor.textContent=this.value"><div class="fila"><button onclick="setDuty()">APLICAR DUTY</button><button class="verde" onclick="power(1)">ENCENDER</button><button class="rojo" onclick="power(0)">APAGAR</button></div></section>
<section class="panel"><h3>Modo</h3><div class="fila"><button onclick="mode(0)">MANUAL</button><button onclick="mode(1)">AUTOMATICO</button></div></section>
<section class="panel"><h3>Horarios (maximo 10)</h3><p>Hora <input type="time" id="hora"></p><p>Duty % <input type="number" id="nivel" min="0" max="90" value="50"></p><button onclick="addSchedule()">AGREGAR</button><div id="lista"></div></section>
<section class="panel"><h3>Sincronizar hora</h3><input type="datetime-local" id="fecha"><button onclick="syncTime()">SINCRONIZAR</button><p><small>La hora se toma del telefono o computadora.</small></p></section></main>
<script>
async function req(u){let r=await fetch(u);let t=await r.text();if(!r.ok)throw Error(t);return t}
async function setDuty(){try{await req('/api/set?duty='+duty.value);refresh()}catch(e){alert(e)}}
async function power(v){try{await req('/api/power?estado='+v);refresh()}catch(e){alert(e)}}
async function mode(v){try{await req('/api/mode?modo='+v);refresh()}catch(e){alert(e)}}
async function addSchedule(){if(!hora.value){alert('Selecciona una hora');return}let n=Number(nivel.value);if(!Number.isInteger(n)||n<0||n>90){alert('Duty entre 0 y 90');return}try{await req('/api/schedules/add?hora='+hora.value+'&duty='+n);refresh()}catch(e){alert(e)}}
async function delSchedule(i){try{await req('/api/schedules/delete?id='+i);refresh()}catch(e){alert(e)}}
async function toggleSchedule(i){try{await req('/api/schedules/toggle?id='+i);refresh()}catch(e){alert(e)}}
async function syncTime(){if(!fecha.value){alert('Selecciona fecha y hora');return}let ep=Math.floor(new Date(fecha.value).getTime()/1000);try{await req('/api/time?epoch='+ep);refresh();alert('Hora sincronizada')}catch(e){alert(e)}}
async function refresh(){try{let d=await (await fetch('/api/status')).json();document.getElementById('estado').textContent=d.activo?'ENCENDIDO':'APAGADO';document.getElementById('modo').textContent=d.automatico?'AUTOMATICO':'MANUAL';document.getElementById('dutyEstado').textContent=d.duty+' %';document.getElementById('horaEstado').textContent=d.hora?'SI':'NO';duty.value=d.duty;valor.textContent=d.duty;let a=await (await fetch('/api/schedules')).json();lista.innerHTML=a.map(x=>`<div class="item"><b>${x.hora}</b> - ${x.duty}% - ${x.habilitado?'ACTIVO':'INACTIVO'}<br><button class="gris" onclick="toggleSchedule(${x.id})">${x.habilitado?'DESACTIVAR':'ACTIVAR'}</button><button class="rojo" onclick="delSchedule(${x.id})">ELIMINAR</button></div>`).join('')||'<small>Sin horarios guardados.</small>'}catch(e){}}
refresh();setInterval(refresh,3000);
</script></body></html>
)HTML";

void guardarConfig(){prefs.putUChar("duty",dutyActual);prefs.putBool("activo",sistemaActivo);prefs.putBool("auto",modoAutomatico);}
void cargarConfig(){dutyActual=prefs.getUChar("duty",50);if(dutyActual>90)dutyActual=50;sistemaActivo=prefs.getBool("activo",true);modoAutomatico=prefs.getBool("auto",false);}
void guardarHorarios(){prefs.putBytes("horarios",horarios,sizeof(horarios));}
void cargarHorarios(){memset(horarios,0,sizeof(horarios));if(prefs.getBytesLength("horarios")==sizeof(horarios))prefs.getBytes("horarios",horarios,sizeof(horarios));for(int i=0;i<MAX_HORARIOS;i++){if(horarios[i].hora>23||horarios[i].minuto>59||horarios[i].duty>90){memset(&horarios[i],0,sizeof(Horario));}horarios[i].ultimoDia=-1;}}

void iniciarESPNow(){
  if(esp_now_init()!=ESP_OK){Serial.println("Error al iniciar ESP-NOW");while(true)delay(1000);}
  esp_now_peer_info_t peer={};memcpy(peer.peer_addr,broadcastAddress,6);peer.channel=WIFI_CHANNEL;peer.ifidx=WIFI_IF_AP;peer.encrypt=false;
  if(!esp_now_is_peer_exist(broadcastAddress)){esp_err_t e=esp_now_add_peer(&peer);if(e!=ESP_OK)Serial.printf("Error agregando peer: %d\n",e);}
}
void enviarDatos(){DatosPWM d={PWM_FREQUENCY,dutyActual,(uint8_t)(sistemaActivo?1:0),++contador};esp_err_t e=esp_now_send(broadcastAddress,(uint8_t*)&d,sizeof(d));if(e!=ESP_OK)Serial.printf("ESP-NOW envio error: %d\n",e);}

void ejecutarHorarios(){if(!modoAutomatico||!horaSincronizada)return;time_t ahora=time(nullptr);struct tm t;localtime_r(&ahora,&t);int minuto=t.tm_hour*60+t.tm_min;for(int i=0;i<MAX_HORARIOS;i++){Horario &h=horarios[i];if(!h.ocupado||!h.habilitado)continue;if(minuto==h.hora*60+h.minuto&&h.ultimoDia!=t.tm_yday){dutyActual=h.duty;sistemaActivo=(h.duty>0);h.ultimoDia=t.tm_yday;guardarConfig();guardarHorarios();Serial.printf("Ejecutado horario %d: %02u:%02u duty %u%%\n",i+1,h.hora,h.minuto,h.duty);}}}

void responderEstado(){String s="{";s+="\"duty\":"+String(dutyActual)+",";s+="\"activo\":"+String(sistemaActivo?"true":"false")+",";s+="\"automatico\":"+String(modoAutomatico?"true":"false")+",";s+="\"hora\":"+String(horaSincronizada?"true":"false")+"}";server.send(200,"application/json",s);}
void apiSet(){if(!server.hasArg("duty")){server.send(400,"text/plain","Falta duty");return;}int v=server.arg("duty").toInt();if(v<0||v>90){server.send(400,"text/plain","Duty fuera de rango");return;}dutyActual=v;sistemaActivo=(v>0);modoAutomatico=false;guardarConfig();server.send(200,"text/plain","OK");}
void apiPower(){if(!server.hasArg("estado")){server.send(400,"text/plain","Falta estado");return;}sistemaActivo=server.arg("estado").toInt()==1;if(!sistemaActivo)dutyActual=0;else if(dutyActual==0)dutyActual=50;modoAutomatico=false;guardarConfig();server.send(200,"text/plain","OK");}
void apiMode(){if(!server.hasArg("modo")){server.send(400,"text/plain","Falta modo");return;}modoAutomatico=server.arg("modo").toInt()==1;guardarConfig();server.send(200,"text/plain","OK");}
void apiTime(){if(!server.hasArg("epoch")){server.send(400,"text/plain","Falta epoch");return;}time_t ep=(time_t)strtoll(server.arg("epoch").c_str(),nullptr,10);if(ep<1700000000){server.send(400,"text/plain","Fecha no valida");return;}struct timeval tv={ep,0};if(settimeofday(&tv,nullptr)!=0){server.send(500,"text/plain","No se pudo ajustar la hora");return;}horaSincronizada=true;server.send(200,"text/plain","OK");}
void apiAdd(){if(!server.hasArg("hora")||!server.hasArg("duty")){server.send(400,"text/plain","Faltan parametros");return;}String x=server.arg("hora");int c=x.indexOf(':');if(c<0){server.send(400,"text/plain","Hora incorrecta");return;}int hh=x.substring(0,c).toInt(),mm=x.substring(c+1).toInt(),dv=server.arg("duty").toInt();if(hh<0||hh>23||mm<0||mm>59||dv<0||dv>90){server.send(400,"text/plain","Valores fuera de rango");return;}int slot=-1;for(int i=0;i<MAX_HORARIOS;i++)if(!horarios[i].ocupado){slot=i;break;}if(slot<0){server.send(409,"text/plain","Limite de 10 horarios alcanzado");return;}horarios[slot].hora=hh;horarios[slot].minuto=mm;horarios[slot].duty=dv;horarios[slot].ocupado=1;horarios[slot].habilitado=1;horarios[slot].ultimoDia=-1;guardarHorarios();server.send(200,"text/plain","OK");}
void apiDelete(){int id=server.hasArg("id")?server.arg("id").toInt():-1;if(id<0||id>=MAX_HORARIOS||!horarios[id].ocupado){server.send(400,"text/plain","ID no valido");return;}memset(&horarios[id],0,sizeof(Horario));horarios[id].ultimoDia=-1;guardarHorarios();server.send(200,"text/plain","OK");}
void apiToggle(){int id=server.hasArg("id")?server.arg("id").toInt():-1;if(id<0||id>=MAX_HORARIOS||!horarios[id].ocupado){server.send(400,"text/plain","ID no valido");return;}horarios[id].habilitado=!horarios[id].habilitado;horarios[id].ultimoDia=-1;guardarHorarios();server.send(200,"text/plain","OK");}
void apiSchedules(){String s="[";bool first=true;for(int i=0;i<MAX_HORARIOS;i++){Horario &h=horarios[i];if(!h.ocupado)continue;if(!first)s+=",";first=false;char hh[6];snprintf(hh,sizeof(hh),"%02u:%02u",h.hora,h.minuto);s+="{\"id\":"+String(i)+",\"hora\":\""+String(hh)+"\",\"duty\":"+String(h.duty)+",\"habilitado\":"+String(h.habilitado?"true":"false")+"}";}s+="]";server.send(200,"application/json",s);}

void setup(){Serial.begin(115200);delay(400);Serial.println("\nMAESTRO ESP32-S3 - GENERADOR PWM");setenv("TZ","CST6",1);tzset();prefs.begin("generador",false);cargarConfig();cargarHorarios();WiFi.mode(WIFI_AP_STA);WiFi.setSleep(false);if(!WiFi.softAP(WIFI_SSID,WIFI_PASSWORD,WIFI_CHANNEL,false,4)){Serial.println("No se pudo crear el AP");while(true)delay(1000);}esp_wifi_set_channel(WIFI_CHANNEL,WIFI_SECOND_CHAN_NONE);Serial.print("AP IP: ");Serial.println(WiFi.softAPIP());iniciarESPNow();
 server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGINA);});server.on("/api/status",HTTP_GET,responderEstado);server.on("/api/set",HTTP_GET,apiSet);server.on("/api/power",HTTP_GET,apiPower);server.on("/api/mode",HTTP_GET,apiMode);server.on("/api/time",HTTP_GET,apiTime);server.on("/api/schedules/add",HTTP_GET,apiAdd);server.on("/api/schedules/delete",HTTP_GET,apiDelete);server.on("/api/schedules/toggle",HTTP_GET,apiToggle);server.on("/api/schedules",HTTP_GET,apiSchedules);server.begin();Serial.println("Servidor listo: http://192.168.4.1");}
void loop(){server.handleClient();ejecutarHorarios();if(millis()-ultimoEnvio>=SEND_INTERVAL){ultimoEnvio=millis();enviarDatos();}delay(2);}
