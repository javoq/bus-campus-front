/*
 * Módulo de bus — LilyGO T-A7670 (ESP32 + A7670SA LTE + GNSS)
 * Proyecto: Sistema IoT de tiempo de llegada de buses (UVM)
 *
 * ═══════════════════════════════════════════════════════════════
 *  PINOUT LILYGO T-A7670 v1.4 (XY-A7670 GPS+ADC):
 * ═══════════════════════════════════════════════════════════════
 *   UART hacia módem:  GPIO 26 (RX ← A7670 TX)
 *                       GPIO 27 (TX → A7670 RX)
 *   PWRKEY/POWER_EN:   GPIO 4
 *   MODEM_RESET:       GPIO 5
 *   LED indicador:     GPIO 12
 *   Botón BOOT:        GPIO 0
 *   Batería ADC:       GPIO 35
 *   Módem:             SIMCOM A7670SA (LTE + GNSS integrado)
 *   NOTA: El módem está conectado internamente en la PCB.
 *         NO requiere cableado externo.
 *         GPIO26/27 corresponde a esta revisión v1.4.
 *
 * ═══════════════════════════════════════════════════════════════
 *  LO QUE HACE:
 * ═══════════════════════════════════════════════════════════════
 *   1. Enciende el módem A7670SA vía PWRKEY.
 *   2. Configura APN y espera registro en la red LTE.
 *   3. Tarea FreeRTOS GNSS: lee posición cada 5s con AT+CGNSSINFO.
 *   4. Tarea FreeRTOS HTTP: envía posición a Supabase cada 10s.
 *   5. Tarea FreeRTOS SMS: si el SMS recibido contiene "ubicacion",
 *      responde al mismo número con un link de Google Maps de la
 *      posición GPS actual. Si no reconoce el comando, envía ayuda.
 *   6. Compatible con multiplexor UART (no usa SoftwareSerial).
 *
 * ═══════════════════════════════════════════════════════════════
 *  LIBRERÍAS NECESARIAS (Arduino IDE → Administrar bibliotecas):
 * ═══════════════════════════════════════════════════════════════
 *   - Ninguna extra; usa HardwareSerial (built-in) y FreeRTOS
 *     (built-in en core ESP32).
 *
 * ═══════════════════════════════════════════════════════════════
 *  CONFIGURACIÓN ANTES DE SUBIR:
 * ═══════════════════════════════════════════════════════════════
 *   Ajusta las constantes marcadas con "AJUSTAR" abajo.
 *
 *   Placa en Arduino IDE: "ESP32 Wrover Module"
 *   Puerto: COMx (con LilyGO conectada por USB)
 *   Velocidad subida: 115200 (si falla, bajar a 921600)
 *
 * ═══════════════════════════════════════════════════════════════
 *  COMANDOS AT DE REFERENCIA (A7670SA / SIMCOM):
 * ═══════════════════════════════════════════════════════════════
 *   AT+CGNSSPWR=1,1     → Enciende GNSS (NO usar CGPSPWR, es de SIM808/SIM7000)
 *   AT+CGNSSINFO        → Obtiene posición (lat/lon en grados+minutos, NO CGPSINF)
 *   AT+HTTPINIT         → Inicia HTTP
 *   AT+HTTPPARA="URL"   → Configura URL
 *   AT+HTTPPARA="CONTENT" → Content-Type
 *   AT+HTTPDATA=len,10000 → Envía body
 *   AT+HTTPACTION=1     → Ejecuta POST
 *   AT+HTTPTERM         → Termina HTTP
 *   AT+CMGF=1           → SMS modo texto
 *   AT+CNMI=2,2,0,0,0   → SMS directo por UART
 *   AT+CMGS="numero"    → Envía SMS (cuerpo termina con Ctrl+Z / 0x1A)
 *   AT+CREG?            → Verifica registro en red
 *   AT+CGACT?           → Verifica contexto PDP activo
 */

#include <Arduino.h>
#include <HardwareSerial.h>
#include <esp_system.h>

// ═══════════════════════════════════════════════════════════════
//  CONFIGURACIÓN — AJUSTA ESTOS VALORES ⬇
// ═══════════════════════════════════════════════════════════════

// Identificador único de este bus (debe coincidir con Supabase)
const char* BUS_ID = "bus_1";

// APN de la SIM (pregunta al operador; ej: "imovil.entelpcs.cl", "bam.entelpcs.cl", "web.tele2.cl")
const char* APN = "bam.entelpcs.cl";

// Datos del proyecto Supabase (Project Settings → API)
const char* SUPABASE_URL    = "https://idyzqzftkavuqunlozxj.supabase.co/rest/v1/gps";
const char* SUPABASE_KEY    = "sb_publishable_nWNQbxZbrc1eo7az0EF26g_CyzQTeX0";

// Coordenadas de los paraderos (se usan para calcular distancias desde el bus)
const double PARADERO_ABAJO_LAT  = -33.0260826;   // Paradero de salida
const double PARADERO_ABAJO_LON  = -71.5631777;
const double PARADERO_ARRIBA_LAT = -33.0712075;   // Universidad (llegada)
const double PARADERO_ARRIBA_LON = -71.5539618;

// Intervalos de operación (ms)
const unsigned long INTERVALO_GNSS_MS = 5000;    // Cada 5s leer GPS
const unsigned long INTERVALO_HTTP_MS = 10000;   // Cada 10s enviar a Supabase

// ═══════════════════════════════════════════════════════════════
//  PINOUT LILYGO T-A7670 v1.4
// ═══════════════════════════════════════════════════════════════


//  CONFIRMADO: responde en GPIO26/27 (UART1)
//  UART hacia módem:  GPIO 26 (RX ← A7670 TX)
//                      GPIO 27 (TX → A7670 RX)
//  PWRKEY/POWER_EN:   GPIO 4
//  MODEM_RESET:       GPIO 5
//  LED indicador:     GPIO 12



#define MODEM_RX_PIN    27
#define MODEM_TX_PIN    26
#define PWRKEY_PIN      4
#define MODEM_RESET_PIN 5
#define MODEM_RESET_LEVEL HIGH
#define MODEM_BAUD      115200

HardwareSerial Modem(1);        // UART1 (v1.4 confirmado)

typedef struct {
  double lat;
  double lon;
  bool   valida;
  unsigned long timestamp;  // millis() de cuando se leyó
} PosicionGPS;

PosicionGPS posicionActual = {0, 0, false, 0};
SemaphoreHandle_t mutexPosicion;   // Protege acceso a posicionActual
SemaphoreHandle_t mutexModem;      // Serializa el acceso al UART del módem (GNSS/HTTP/SMS corren en tareas distintas)

// ─── Prototipos ───
String enviarAT(const String &comando, unsigned long timeoutMs, bool echo);
bool encenderModem();
bool configurarRed();
void tareaGNSS(void *parametro);
void tareaSMS(void *parametro);
void tareaHTTP(void *parametro);

const char* causaResetToString(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    default: return "OTHER";
  }
}

void imprimirDiagnosticoArranque() {
  esp_reset_reason_t reason = esp_reset_reason();
  Serial.println("[DIAG] Reset reason: " + String(causaResetToString(reason)));

  pinMode(35, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(35, ADC_11db);
  int batRaw = analogRead(35);
  int batMv = analogReadMilliVolts(35);
  Serial.println("[DIAG] Battery ADC raw(GPIO35): " + String(batRaw));
  Serial.println("[DIAG] Battery ADC pin mV(GPIO35): " + String(batMv));
  Serial.println("[DIAG] Si el reset fue BROWNOUT o el ADC cae mucho al encender el modem, el problema es alimentacion.");
}

// ═══════════════════════════════════════════════════════════════
//  UTILIDAD: enviar comando AT y leer respuesta
// ═══════════════════════════════════════════════════════════════

String enviarAT(const String &comando, unsigned long timeoutMs = 2000, bool echo = false) {
  // Serializa el acceso al UART: evita que otra tarea (GNSS/HTTP/SMS)
  // escriba/lea el módem al mismo tiempo y corrompa la respuesta.
  if (mutexModem != NULL) xSemaphoreTake(mutexModem, portMAX_DELAY);

  // Vacía buffer de entrada
  while (Modem.available()) Modem.read();

  Modem.println(comando);
  if (echo) Serial.println(">> " + comando);

  String respuesta = "";
  unsigned long inicio = millis();

  while (millis() - inicio < timeoutMs) {
    while (Modem.available()) {
      char c = (char)Modem.read();
      respuesta += c;
    }
    vTaskDelay(1);
  }

  if (echo) {
    Serial.println("<< " + respuesta);
  }

  if (mutexModem != NULL) xSemaphoreGive(mutexModem);
  return respuesta;
}

// ═══════════════════════════════════════════════════════════════
//  ENCENDIDO DEL MÓDEM — 3 estrategias en cascada
// ═══════════════════════════════════════════════════════════════
//  La LilyGO T-A7670 tiene diferentes revisiones de PCB que
//  responden a distintas secuencias PWRKEY. Probamos 3 métodos.

bool encenderModem() {
  Serial.println("[MODEM] Encendiendo A7670SA...");
  pinMode(PWRKEY_PIN, OUTPUT);

  // ─── Estrategia A: POWER_EN = HIGH (algunas revisiones) ───
  // En lugar de pulsar PWRKEY, esta revisión usa GPIO4 como
  // habilitador de alimentación del módem (POWER_EN).
  // HIGH = enciende, LOW = apaga.
  Serial.println("[MODEM] Estrategia A: POWER_EN=HIGH...");
  digitalWrite(PWRKEY_PIN, HIGH);
  delay(5000);  // esperar que bootee

  for (int i = 0; i < 5; i++) {
    String r = enviarAT("AT", 1000);
    if (r.indexOf("OK") != -1) {
      Serial.println("[MODEM] Estrategia A OK (POWER_EN).");
      return true;
    }
    delay(200);
  }

  // ─── Estrategia B: pulso LOW 3s (PWRKEY clásico) ───
  Serial.println("[MODEM] Estrategia B: pulso LOW 3s...");
  digitalWrite(PWRKEY_PIN, HIGH);
  delay(100);
  digitalWrite(PWRKEY_PIN, LOW);
  delay(3000);
  digitalWrite(PWRKEY_PIN, HIGH);

  for (int i = 0; i < 5; i++) {
    String r = enviarAT("AT", 1000);
    if (r.indexOf("OK") != -1) {
      Serial.println("[MODEM] Estrategia B OK.");
      return true;
    }
    delay(200);
  }

  // ─── Estrategia C: mantener LOW (transistor siempre activo) ───
  Serial.println("[MODEM] Estrategia C: LOW permanente...");
  digitalWrite(PWRKEY_PIN, LOW);
  delay(5000);

  for (int i = 0; i < 10; i++) {
    String r = enviarAT("AT", 1000);
    if (r.indexOf("OK") != -1) {
      Serial.println("[MODEM] Estrategia C OK.");
      return true;
    }
    Serial.print(".");
    delay(500);
  }

  // ─── Estrategia D: alternar HIGH/LOW cada 500ms ───
  Serial.println("\n[MODEM] Estrategia D: alternando cada 500ms...");
  for (int ciclo = 0; ciclo < 6; ciclo++) {
    digitalWrite(PWRKEY_PIN, HIGH);
    delay(500);
    digitalWrite(PWRKEY_PIN, LOW);
    delay(500);

    String r = enviarAT("AT", 800);
    if (r.indexOf("OK") != -1) {
      Serial.println("[MODEM] Estrategia D OK.");
      return true;
    }
    Serial.print(".");
  }

  Serial.println("\n[MODEM] ¡No responde tras 4 estrategias!");
  Serial.println("═ Posibles causas ═");
  Serial.println("1. ALIMENTACIÓN: USB de PC da ≤500mA. Usa power bank o fuente 5V/2A.");
  Serial.println("2. SIM: ¿está bien insertada? ¿tiene saldo? ¿no está bloqueada con PIN?");
  Serial.println("3. ANTENA LTE: debe estar conectada para que el módem bootee.");
  Serial.println("4. REVISIÓN: algunas LilyGO T-A7670 v1.1 usan GPIO4 al revés.");
  Serial.println("5. PRUEBA MANUAL: toca PWRKEY (botón físico) 2s mientras ves el monitor.");
  return false;
}

// ═══════════════════════════════════════════════════════════════
//  CONFIGURACIÓN DE RED CELULAR
// ═══════════════════════════════════════════════════════════════

bool configurarRed() {
  Serial.println("[RED] Configurando APN...");

  // Configurar contexto PDP
  String cmd = "AT+CGDCONT=1,\"IP\",\"" + String(APN) + "\"";
  String r = enviarAT(cmd, 3000, true);
  if (r.indexOf("OK") == -1) {
    Serial.println("[RED] Fallo al configurar contexto PDP");
    return false;
  }

  // Autenticación PAP (Entel Chile requiere usuario/contraseña)
  // Usuario y contraseña típicos de Entel: entelpcs / entelpcs
  // AT+CGAUTH=<cid>,<auth_type 1=PAP>,<usuario>,<contraseña>
  Serial.println("[RED] Configurando autenticación PAP...");
  r = enviarAT("AT+CGAUTH=1,1,\"entelpcs\",\"entelpcs\"", 3000, true);
  if (r.indexOf("OK") == -1) {
    Serial.println("[RED] PAP puede no ser necesario, continuando...");
  }

  // Esperar registro en la red LTE ANTES de activar el contexto PDP
  // (AT+CGACT falla si el módem aún no encontró/registró la red)
  Serial.println("[RED] Esperando registro en la red...");
  bool registrado = false;
  for (int i = 0; i < 30; i++) {  // hasta 30s
    if (i % 5 == 0) {
      String csq = enviarAT("AT+CSQ", 1000);
      // +CSQ: <rssi>,<ber>  rssi=0..31 (mas alto=mejor senal), 99=sin senal/no medible
      Serial.println("[RED] " + csq);
    }
    r = enviarAT("AT+CREG?", 2000);
    // +CREG: <n>,<stat>  donde stat=1 (home) o 5 (roaming)
    if (r.indexOf("+CREG:") != -1) {
      if (r.indexOf(",1") != -1 || r.indexOf(",5") != -1) {
        Serial.println("[RED] Registrado en la red LTE");
        registrado = true;
        break;
      }
    }
    Serial.print(".");
    delay(1000);
  }
  if (!registrado) {
    Serial.println("\n[RED] No se pudo registrar en la red. ¿SIM valida? ¿Antena conectada?");
    return false;
  }

  // Activar contexto PDP (ya con red registrada)
  r = enviarAT("AT+CGACT=1,1", 10000, true);
  if (r.indexOf("OK") == -1 && r.indexOf("ALREADY") == -1) {
    Serial.println("[RED] Fallo al activar contexto PDP");
    return false;
  }

  return true;
}

// ═══════════════════════════════════════════════════════════════
//  FÓRMULA HAVERSINE — distancia en metros entre dos coordenadas
// ═══════════════════════════════════════════════════════════════

double distanciaMetros(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371000.0;  // Radio terrestre en metros
  double dLat = (lat2 - lat1) * DEG_TO_RAD;
  double dLon = (lon2 - lon1) * DEG_TO_RAD;
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(lat1 * DEG_TO_RAD) * cos(lat2 * DEG_TO_RAD) *
             sin(dLon / 2) * sin(dLon / 2);
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}

// ═══════════════════════════════════════════════════════════════
//  PARSEO DE RESPUESTA AT+CGNSSINFO (formato real SIMCOM A76XX)
// ═══════════════════════════════════════════════════════════════
// Ejemplo de respuesta con fix:
// +CGNSSINFO: 2,10,,,3304.339394,S,07133.259871,W,090126,103245.0,45.0,0.12,,
//                    ^lat(DDMM.MMMMMM) ^N/S  ^lon(DDDMM.MMMMMM) ^E/W
// Sin fix, todos los campos vienen vacíos:
// +CGNSSINFO: ,,,,,,,,
//
// Nota: en este firmware lat/lon vienen YA en grados decimales
// (ej. "33.0708008"), no en formato grados+minutos. Solo hay que
// aplicar el signo segun N/S, E/W. (Confirmado con fix real en terreno.)

bool parsearGPS(const String &resp, double &lat, double &lon) {
  int idx = resp.indexOf("+CGNSSINFO:");
  if (idx == -1) return false;

  int inicio = idx + 11;

  // Separar todos los campos por coma
  String campos[20];
  int numCampos = 0;
  int desde = inicio;
  for (int i = desde; i <= resp.length() && numCampos < 20; i++) {
    if (i == resp.length() || resp.charAt(i) == ',' || resp.charAt(i) == '\r' || resp.charAt(i) == '\n') {
      String token = resp.substring(desde, i);
      token.trim();
      campos[numCampos++] = token;
      desde = i + 1;
      if (i == resp.length()) break;
      if (resp.charAt(i) == '\n' && numCampos > 1) break;  // fin de la linea de datos
    }
  }

  // Buscar el campo "N" o "S" (marca la latitud justo antes) y "E"/"W" (marca la longitud justo antes)
  int idxNS = -1, idxEW = -1;
  for (int i = 0; i < numCampos; i++) {
    if (campos[i] == "N" || campos[i] == "S") idxNS = i;
    if (campos[i] == "E" || campos[i] == "W") idxEW = i;
  }

  if (idxNS < 1 || idxEW < 1) return false;  // sin fix: campos vacios, no hay N/S ni E/W

  String latToken = campos[idxNS - 1];
  String lonToken = campos[idxEW - 1];
  if (latToken.length() == 0 || lonToken.length() == 0) return false;

  lat = latToken.toDouble();
  lon = lonToken.toDouble();

  if (campos[idxNS] == "S") lat = -lat;
  if (campos[idxEW] == "W") lon = -lon;

  // Validación básica: coordenadas de Chile están alrededor de -33, -71
  return (lat > -90 && lat < 0 && lon > -100 && lon < -30);
}

// ═══════════════════════════════════════════════════════════════
//  TAREA 1: GNSS — lee posición periódicamente
// ═══════════════════════════════════════════════════════════════

void tareaGNSS(void *parametro) {
  // Enciende el receptor GNSS (comando correcto para A76XX: CGNSSPWR, no CGPSPWR)
  enviarAT("AT+CGNSSPWR=1,1", 2000);
  delay(2000);  // tiempo para que arranque el GNSS

  Serial.println("[GNSS] Receptor encendido, esperando fix...");

  for (;;) {
    // AT+CGNSSINFO devuelve datos de fix (comando correcto para A76XX, no CGPSINF)
    String resp = enviarAT("AT+CGNSSINFO", 3000);

    double latBuf = 0, lonBuf = 0;
    if (parsearGPS(resp, latBuf, lonBuf)) {
      if (xSemaphoreTake(mutexPosicion, pdMS_TO_TICKS(200)) == pdTRUE) {
        posicionActual.lat = latBuf;
        posicionActual.lon = lonBuf;
        posicionActual.valida = true;
        posicionActual.timestamp = millis();
        xSemaphoreGive(mutexPosicion);

        Serial.print("[GNSS] Fix: ");
        Serial.print(latBuf, 6);
        Serial.print(", ");
        Serial.println(lonBuf, 6);
      }
    } else {
      Serial.println("[GNSS] Sin fix aún");
    }

    vTaskDelay(pdMS_TO_TICKS(INTERVALO_GNSS_MS));
  }
}

// ═══════════════════════════════════════════════════════════════
//  TAREA 2: SMS — al recibir cualquier SMS, responde con la
//  ubicación GPS actual como link de Google Maps
// ═══════════════════════════════════════════════════════════════

// Extrae el número remitente de la línea de cabecera +CMT:
// Formato: +CMT: "+569XXXXXXXX","","25/01/12,20:30:00-16"
String extraerNumeroCMT(const String &lineaCMT) {
  int idx = lineaCMT.indexOf("+CMT:");
  if (idx == -1) return "";
  int q1 = lineaCMT.indexOf('"', idx);
  if (q1 == -1) return "";
  int q2 = lineaCMT.indexOf('"', q1 + 1);
  if (q2 == -1) return "";
  return lineaCMT.substring(q1 + 1, q2);
}

// Arma el link de Google Maps con la última posición GPS válida.
// Devuelve "" si aún no hay fix.
String generarLinkUbicacion() {
  PosicionGPS copia;
  bool hayDatos = false;

  if (xSemaphoreTake(mutexPosicion, pdMS_TO_TICKS(200)) == pdTRUE) {
    copia = posicionActual;
    hayDatos = posicionActual.valida;
    xSemaphoreGive(mutexPosicion);
  }

  if (!hayDatos) return "";
  return "https://maps.google.com/?q=" + String(copia.lat, 6) + "," + String(copia.lon, 6);
}

// Envía un SMS de texto plano vía AT+CMGS (modo texto, requiere AT+CMGF=1 previo)
void enviarSMS(const String &numero, const String &mensaje) {
  if (mutexModem != NULL) xSemaphoreTake(mutexModem, portMAX_DELAY);

  while (Modem.available()) Modem.read();  // vacía buffer previo

  Modem.print("AT+CMGS=\"" + numero + "\"\r");

  // Esperar el prompt '>' donde el módem espera el cuerpo del mensaje
  unsigned long inicio = millis();
  bool prompt = false;
  while (millis() - inicio < 5000) {
    if (Modem.available()) {
      char c = (char)Modem.read();
      if (c == '>') { prompt = true; break; }
    }
  }
  if (!prompt) {
    Serial.println("[SMS] No se recibió el prompt '>' para enviar SMS");
    if (mutexModem != NULL) xSemaphoreGive(mutexModem);
    return;
  }

  Modem.print(mensaje);
  Modem.write(0x1A);  // Ctrl+Z: termina el mensaje y dispara el envío

  String resp = "";
  inicio = millis();
  while (millis() - inicio < 10000) {
    while (Modem.available()) {
      resp += (char)Modem.read();
    }
    if (resp.indexOf("+CMGS:") != -1 || resp.indexOf("ERROR") != -1) break;
    vTaskDelay(pdMS_TO_TICKS(50));
  }

  if (resp.indexOf("+CMGS:") != -1) {
    Serial.println("[SMS] Ubicación enviada a " + numero);
  } else {
    Serial.println("[SMS] Fallo al enviar SMS a " + numero + ": " + resp);
  }

  if (mutexModem != NULL) xSemaphoreGive(mutexModem);
}

void responderConUbicacion(const String &numero) {
  String link = generarLinkUbicacion();
  String mensaje;

  if (link.length() > 0) {
    mensaje = "Ubicacion actual del bus: " + link;
  } else {
    mensaje = "Aun no hay fix de GPS, intenta de nuevo en unos segundos.";
  }

  Serial.println("[SMS] Respondiendo a " + numero + ": " + mensaje);
  enviarSMS(numero, mensaje);
}

// Quita tildes básicas para que "ubicación" también matchee "ubicacion"
String normalizarTexto(const String &texto) {
  String out = texto;
  out.toLowerCase();
  out.replace("á", "a");
  out.replace("é", "e");
  out.replace("í", "i");
  out.replace("ó", "o");
  out.replace("ú", "u");
  return out;
}

// Interpreta el texto del SMS y responde según el comando reconocido
void procesarComandoSMS(const String &numero, const String &cuerpo) {
  String texto = normalizarTexto(cuerpo);

  if (texto.indexOf("ubicacion") != -1) {
    responderConUbicacion(numero);
  } else {
    Serial.println("[SMS] Comando no reconocido de " + numero);
    enviarSMS(numero, "Comando no reconocido. Envia UBICACION para recibir la posicion del bus.");
  }
}

void tareaSMS(void *parametro) {
  // Configurar SMS en modo texto
  enviarAT("AT+CMGF=1", 1000);
  // Configurar para que SMS entrantes se reciban por UART como +CMT
  enviarAT("AT+CNMI=2,2,0,0,0", 1000);

  String buffer = "";

  for (;;) {
    // Toma el mutex solo mientras drena bytes ya disponibles; si otra tarea
    // está a mitad de un comando AT, se salta este ciclo y reintenta en 200ms.
    bool tieneLock = (mutexModem == NULL) || (xSemaphoreTake(mutexModem, pdMS_TO_TICKS(50)) == pdTRUE);

    bool huboMensaje = false;
    String numeroRecibido, cuerpoRecibido;

    if (tieneLock) {
      while (Modem.available()) {
        char c = (char)Modem.read();
        buffer += c;

        // Detecta indicación de SMS entrante: +CMT: "+569XXXXXXXX","","25/01/12,20:30:00-16"
        if (buffer.indexOf("+CMT:") != -1 && c == '\n') {
          numeroRecibido = extraerNumeroCMT(buffer);

          // El siguiente bloque hasta '\n' es el cuerpo del mensaje
          unsigned long inicio = millis();
          String cuerpo = "";
          while (millis() - inicio < 3000) {
            if (Modem.available()) {
              char c2 = (char)Modem.read();
              cuerpo += c2;
              if (c2 == '\n') break;
            }
          }
          cuerpo.trim();
          cuerpoRecibido = cuerpo;
          huboMensaje = true;
          buffer = "";
        }

        // Evita que el buffer crezca sin control
        if (buffer.length() > 500) {
          buffer = "";
        }
      }

      if (mutexModem != NULL) xSemaphoreGive(mutexModem);
    }

    // Procesar el comando FUERA del mutex: procesarComandoSMS() llama a
    // enviarSMS(), que vuelve a tomar el mutex (evita deadlock).
    if (huboMensaje && numeroRecibido.length() > 0) {
      Serial.println("[SMS] Recibido de " + numeroRecibido + ": " + cuerpoRecibido);
      procesarComandoSMS(numeroRecibido, cuerpoRecibido);
    }

    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ═══════════════════════════════════════════════════════════════
//  TAREA 3: HTTP — envía posición a Supabase vía LTE
// ═══════════════════════════════════════════════════════════════

void tareaHTTP(void *parametro) {
  vTaskDelay(pdMS_TO_TICKS(5000));  // Esperar a que GNSS tenga fix

  for (;;) {
    PosicionGPS copia;
    bool hayDatos = false;

    if (xSemaphoreTake(mutexPosicion, pdMS_TO_TICKS(200)) == pdTRUE) {
      copia = posicionActual;
      hayDatos = posicionActual.valida;
      xSemaphoreGive(mutexPosicion);
    }

    if (!hayDatos) {
      Serial.println("[HTTP] Sin posición GPS aún, omitiendo envío.");
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
      continue;
    }

    // Calcular distancias a los paraderos
    double distAbajo  = distanciaMetros(copia.lat, copia.lon,
                                        PARADERO_ABAJO_LAT, PARADERO_ABAJO_LON);
    double distArriba = distanciaMetros(copia.lat, copia.lon,
                                        PARADERO_ARRIBA_LAT, PARADERO_ARRIBA_LON);

    // Construir payload JSON
    String json = "{";
    json += "\"bus_id\":\"" + String(BUS_ID) + "\",";
    json += "\"lat\":" + String(copia.lat, 6) + ",";
    json += "\"lon\":" + String(copia.lon, 6) + ",";
    json += "\"dist_paradero_abajo_m\":" + String(distAbajo, 1) + ",";
    json += "\"dist_paradero_arriba_m\":" + String(distArriba, 1);
    json += "}";

    Serial.println("[HTTP] Enviando posición a Supabase...");
    Serial.println("[HTTP] Payload: " + json);

    // ─────────────────────────────────────────────────────────
    //  Secuencia HTTP vía AT (SIMCOM A7670SA)
    // ─────────────────────────────────────────────────────────

    // 1. Inicializar HTTP
    String resp = enviarAT("AT+HTTPINIT", 3000, true);
    if (resp.indexOf("OK") == -1 && resp.indexOf("ALREADY") == -1) {
      Serial.println("[HTTP] Fallo AT+HTTPINIT");
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
      continue;
    }

    // 2. Configurar URL. El apikey va como query param (Supabase/PostgREST
    // lo acepta igual que en header) para evitar AT+HTTPPARA="USERDATA",
    // que falla en este firmware al mandar varias cabeceras multilinea.
    String urlConApikey = String(SUPABASE_URL) + "?apikey=" + String(SUPABASE_KEY);
    resp = enviarAT("AT+HTTPPARA=\"URL\",\"" + urlConApikey + "\"", 2000, true);
    if (resp.indexOf("OK") == -1) {
      Serial.println("[HTTP] Fallo al configurar URL");
      enviarAT("AT+HTTPTERM", 500);
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
      continue;
    }

    // 3. Configurar Content-Type
    resp = enviarAT("AT+HTTPPARA=\"CONTENT\",\"application/json\"", 1000, true);
    if (resp.indexOf("OK") == -1) {
      Serial.println("[HTTP] Fallo al configurar Content-Type");
      enviarAT("AT+HTTPTERM", 500);
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
      continue;
    }

    // 5. Enviar el body con HTTPDATA
    String dataCmd = "AT+HTTPDATA=" + String(json.length()) + ",10000";
    resp = enviarAT(dataCmd, 2000, true);
    if (resp.indexOf("DOWNLOAD") == -1 && resp.indexOf(">") == -1) {
      Serial.println("[HTTP] Fallo en HTTPDATA (no recibe datos)");
      enviarAT("AT+HTTPTERM", 500);
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
      continue;
    }

    // Enviar el JSON como datos
    Modem.print(json);
    delay(500);

    // 6. Ejecutar POST (HTTPACTION=1)
    resp = enviarAT("AT+HTTPACTION=1", 10000, true);
    // Buscar código de respuesta HTTP
    // +HTTPACTION: 1,200,123  → 1=POST, 200=OK, 123=bytes

    int httpCode = 0;
    int idx = resp.indexOf("+HTTPACTION: 1,");
    if (idx != -1) {
      String resto = resp.substring(idx + 15);
      httpCode = resto.substring(0, resto.indexOf(',')).toInt();
    }

    if (httpCode == 200 || httpCode == 201) {
      Serial.println("[HTTP] ✓ Datos enviados a Supabase (HTTP " + String(httpCode) + ")");
    } else {
      Serial.println("[HTTP] ✗ Error HTTP " + String(httpCode));
      // Leer cuerpo de respuesta para diagnóstico
      String bodyResp = enviarAT("AT+HTTPREAD", 2000);
      Serial.println("[HTTP] Cuerpo respuesta: " + bodyResp);
    }

    // 7. Terminar sesión HTTP
    enviarAT("AT+HTTPTERM", 1000);

    vTaskDelay(pdMS_TO_TICKS(INTERVALO_HTTP_MS));
  }
}

// ═══════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════

void setup() {
  // Mutex del módem: crearlo antes de la primera llamada a enviarAT()
  mutexModem = xSemaphoreCreateMutex();

  // LED indicador: GPIO12 en LilyGO T-A7670
  pinMode(12, OUTPUT);
  digitalWrite(12, HIGH);  // enciendo LED rojo (indica código ejecutándose)

  Serial.begin(115200);
  delay(1000);
  Serial.println("\n\n══════════════════════════════");
  Serial.println(" Bus Tracker — LilyGO T-A7670");
  Serial.println("══════════════════════════════");
  Serial.println("[SETUP] LED_BUILTIN encendido = código ejecutándose");
  imprimirDiagnosticoArranque();

  // Inicializar UART hacia el módem en el pinout fijo de esta revisión.
  Modem.begin(MODEM_BAUD, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(500);

  // Dejar el reset del módem en un estado conocido antes de tocar PWRKEY.
#ifdef MODEM_RESET_PIN
  pinMode(MODEM_RESET_PIN, OUTPUT);
  digitalWrite(MODEM_RESET_PIN, !MODEM_RESET_LEVEL);
  delay(100);
  digitalWrite(MODEM_RESET_PIN, MODEM_RESET_LEVEL);
  delay(2600);
  digitalWrite(MODEM_RESET_PIN, !MODEM_RESET_LEVEL);
#endif

  // Encender módem A7670SA (si no responde aún)
  bool modemListo = encenderModem();

  // Si ninguna estrategia de encendido confirmó respuesta, reintentamos
  // el test UART unas veces más antes de rendirnos (boot lento por SIM/red).
  Serial.println("[SETUP] Test UART: enviando AT en GPIO26/27 tras encender módem...");
  for (int intento = 0; intento < 5 && !modemListo; intento++) {
    String r = enviarAT("AT", 1500);
    if (r.indexOf("OK") != -1) {
      modemListo = true;
      break;
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }

  if (modemListo) {
    Serial.println("[SETUP] ✅ Módem responde en GPIO26/27.");
  } else {
    Serial.println("[SETUP] ⚠ Sin respuesta tras encendido. Revisar PWRKEY, reset y alimentación.");
    Serial.println("[FATAL] Módem no responde, no tiene sentido configurar la red. Reiniciando en 30s...");
    delay(30000);
    ESP.restart();
  }

  // Configurar red celular (solo si el módem realmente responde a AT)
  if (!configurarRed()) {
    Serial.println("[FATAL] No se pudo conectar a la red. Reiniciando en 30s...");
    delay(30000);
    ESP.restart();
  }

  // Crear mutex para compartir posición entre tareas
  mutexPosicion = xSemaphoreCreateMutex();
  if (mutexPosicion == NULL) {
    Serial.println("[FATAL] No se pudo crear mutex. Reiniciando...");
    delay(1000);
    ESP.restart();
  }

  // Crear tareas FreeRTOS
  // Tarea GNSS: core 1 (ESP32-WROVER-E tiene 2 cores)
  xTaskCreatePinnedToCore(
    tareaGNSS,      // función
    "TareaGNSS",    // nombre
    4096,           // stack size
    NULL,           // parámetros
    2,              // prioridad (más alta que HTTP para tener posiciones frescas)
    NULL,           // handle
    1               // core 1 (pro)
  );

  // Tarea SMS: core 1
  xTaskCreatePinnedToCore(
    tareaSMS,
    "TareaSMS",
    4096,
    NULL,
    1,
    NULL,
    1
  );

  // Tarea HTTP: core 0 (no tan crítica como GNSS)
  xTaskCreatePinnedToCore(
    tareaHTTP,
    "TareaHTTP",
    6144,           // stack más grande por uso de String
    NULL,
    1,
    NULL,
    0
  );

  Serial.println("[SETUP] Tareas FreeRTOS creadas. Iniciando operación.");
  Serial.println("[SETUP] Bus ID: " + String(BUS_ID));
  Serial.println("[SETUP] APN: " + String(APN));
  Serial.println("[SETUP] Intervalo GNSS: " + String(INTERVALO_GNSS_MS) + "ms");
  Serial.println("[SETUP] Intervalo HTTP: " + String(INTERVALO_HTTP_MS) + "ms");
}

// ═══════════════════════════════════════════════════════════════
//  LOOP — todo el trabajo lo hacen las tareas FreeRTOS
// ═══════════════════════════════════════════════════════════════

void loop() {
  vTaskDelay(pdMS_TO_TICKS(5000));
}
