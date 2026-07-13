/*
 * Paradero LCD — ESP32 DevKit V1 + LCD 1602 (modo 4 bits)
 * Proyecto: Sistema IoT de tiempo de llegada de buses (UVM)
 *
 * ═══════════════════════════════════════════════════════════
 *  PINOUT LCD 1602:
 * ═══════════════════════════════════════════════════════════
 *   RS -> GPIO 19   E  -> GPIO 23
 *   D4 -> GPIO 18   D5 -> GPIO 5
 *   D6 -> GPIO 26   D7 -> GPIO 27
 *   RW -> GND (fijo)
 *
 * ═══════════════════════════════════════════════════════════
 *  FLUJO DE CONSULTA (cada 10s):
 * ═══════════════════════════════════════════════════════════
 *   1. Consulta tabla "servicio" → si activo=false, muestra
 *      "No hay buses disponibles hoy".
 *   2. Consulta tabla "gps" (última posición del bus).
 *   3. Consulta tabla "horarios" (próxima salida).
 *   4. Calcula ETA localmente y actualiza LCD.
 *
 * ═══════════════════════════════════════════════════════════
 *  LIBRERÍAS (Arduino IDE → Administrar bibliotecas):
 * ═══════════════════════════════════════════════════════════
 *   - LiquidCrystal (built-in)
 *   - ArduinoJson (by Benoit Blanchon)
 *   - WiFi.h + HTTPClient.h (built-in core ESP32)
 * ═══════════════════════════════════════════════════════════
 */

#include <LiquidCrystal.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ═══════════════════════════════════════════════════════════
//  CONFIGURACIÓN — AJUSTA ESTOS VALORES ⬇
// ═══════════════════════════════════════════════════════════

const char* WIFI_SSID     = "DOGO";
const char* WIFI_PASSWORD = "M_alejandro_z191712";

// ─── Supabase ───
const char* SUPABASE_URL = "https://idyzqzftkavuqunlozxj.supabase.co";
const char* SUPABASE_KEY = "sb_publishable_nWNQbxZbrc1eo7az0EF26g_CyzQTeX0";

// ID del bus que monitorea este paradero
const char* BUS_ID = "bus_1";

// Coordenadas de los paraderos
const double PARADERO_ABAJO_LAT  = -33.0260826;   // Paradero salida
const double PARADERO_ABAJO_LON  = -71.5631777;
const double PARADERO_ARRIBA_LAT = -33.0712075;   // Universidad
const double PARADERO_ARRIBA_LON = -71.5539618;

// Velocidad promedio estimada del bus (km/h) para cálculo de ETA
const float VELOCIDAD_PROMEDIO_KMH = 20.0;

const unsigned long INTERVALO_CONSULTA_MS = 10000; // cada 10s

// ═══════════════════════════════════════════════════════════
//  GLOBALES
// ═══════════════════════════════════════════════════════════

LiquidCrystal lcd(19, 23, 18, 5, 26, 27);
unsigned long ultimaConsulta = 0;
unsigned long ultimoIntentoReconexion = 0;
unsigned long reconexionEsperaMs = 1000;
bool wifiConectado = false;

// ═══════════════════════════════════════════════════════════
//  HAVERSINE
// ═══════════════════════════════════════════════════════════

double distanciaMetros(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371000.0;
  double dLat = (lat2 - lat1) * DEG_TO_RAD;
  double dLon = (lon2 - lon1) * DEG_TO_RAD;
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(lat1 * DEG_TO_RAD) * cos(lat2 * DEG_TO_RAD) *
             sin(dLon / 2) * sin(dLon / 2);
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}

// ═══════════════════════════════════════════════════════════
//  SUPABASE REST HELPER
// ═══════════════════════════════════════════════════════════

String consultarSupabase(const String &tabla, const String &params) {
  if (WiFi.status() != WL_CONNECTED) return "";

  HTTPClient http;
  String url = String(SUPABASE_URL) + "/rest/v1/" + tabla + "?" + params;

  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);

  int codigoHttp = http.GET();
  String respuesta = "";

  if (codigoHttp == 200) {
    respuesta = http.getString();
  } else {
    Serial.println("[HTTP] Error " + String(codigoHttp) + " en " + tabla);
  }

  http.end();
  return respuesta;
}

// ═══════════════════════════════════════════════════════════
//  CONSULTAR SERVICIO — tabla "servicio"
// ═══════════════════════════════════════════════════════════

bool consultarServicioActivo() {
  String json = consultarSupabase("servicio", "select=activo,mensaje&limit=1");

  if (json.length() == 0) return true;

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, json);

  if (err || doc.size() == 0) return true;

  bool activo = doc[0]["activo"] | true;

  if (!activo) {
    const char* mensaje = doc[0]["mensaje"] | "No hay buses hoy";
    mostrarServicioInactivo(mensaje);
  }

  return activo;
}

// ═══════════════════════════════════════════════════════════
//  CONSULTAR GPS — última posición del bus
// ═══════════════════════════════════════════════════════════

bool consultarUltimaPosicion(double &lat, double &lon) {
  String json = consultarSupabase("gps",
    "select=lat,lon&bus_id=eq." + String(BUS_ID) +
    "&order=created_at.desc&limit=1"
  );

  if (json.length() == 0) return false;

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, json);

  if (err || doc.size() == 0) return false;

  lat = doc[0]["lat"] | 0.0;
  lon = doc[0]["lon"] | 0.0;

  return (lat != 0 && lon != 0);
}

// ═══════════════════════════════════════════════════════════
//  CONSULTAR HORARIOS — próxima salida
// ═══════════════════════════════════════════════════════════

String consultarProximaSalida() {
  String json = consultarSupabase("horarios",
    "select=salida&bus=eq." + String(BUS_ID) +
    "&order=salida.asc&limit=1"
  );

  if (json.length() == 0) return "--:--";

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, json);

  if (err || doc.size() == 0) return "--:--";

  const char* salida = doc[0]["salida"] | "--:--";
  return String(salida);
}

// ═══════════════════════════════════════════════════════════
//  CALCULAR ETA (minutos para llegar a la universidad)
// ═══════════════════════════════════════════════════════════

int calcularETA(double busLat, double busLon) {
  double distRestante = distanciaMetros(busLat, busLon,
                                         PARADERO_ARRIBA_LAT, PARADERO_ARRIBA_LON);
  if (distRestante < 50) return 0;

  double velMs = VELOCIDAD_PROMEDIO_KMH * 1000.0 / 3600.0;
  int etaMin = (int)(distRestante / velMs / 60.0);
  return (etaMin < 1) ? 1 : etaMin;
}

// ═══════════════════════════════════════════════════════════
//  CONSULTA COMPLETA
// ═══════════════════════════════════════════════════════════

void realizarConsulta() {
  if (!consultarServicioActivo()) return;

  double busLat, busLon;
  if (!consultarUltimaPosicion(busLat, busLon)) {
    mostrarError("Sin datos bus");
    return;
  }

  int etaMinutos = calcularETA(busLat, busLon);
  String proximaSalida = consultarProximaSalida();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Llega en ");
  lcd.print(etaMinutos);
  lcd.print(" min   ");

  lcd.setCursor(0, 1);
  lcd.print("Sale: ");
  lcd.print(proximaSalida);
  lcd.print("       ");
}

// ═══════════════════════════════════════════════════════════
//  FUNCIONES LCD
// ═══════════════════════════════════════════════════════════

void mostrarServicioInactivo(const char* mensaje) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Servicio:");
  lcd.setCursor(0, 1);
  int len = strlen(mensaje);
  for (int i = 0; i < 16; i++) {
    lcd.print((i < len) ? mensaje[i] : ' ');
  }
}

void mostrarError(const char* mensaje) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Error:");
  lcd.setCursor(0, 1);
  int len = strlen(mensaje);
  for (int i = 0; i < 16; i++) {
    lcd.print((i < len) ? mensaje[i] : ' ');
  }
}

// ═══════════════════════════════════════════════════════════
//  WIFI
// ═══════════════════════════════════════════════════════════

void conectarWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Conectando...");

  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 30) {
    delay(500);
    Serial.print(".");
    intentos++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiConectado = true;
    reconexionEsperaMs = 1000;
    Serial.println("\n[WiFi] OK. IP: " + WiFi.localIP().toString());
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi OK");
    delay(1000);
  } else {
    wifiConectado = false;
    Serial.println("\n[WiFi] Fallo conexion");
  }
}

// ═══════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  lcd.begin(16, 2);

  conectarWiFi();

  if (wifiConectado) {
    realizarConsulta();
  } else {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Sin WiFi");
  }

  ultimaConsulta = millis();
}

// ═══════════════════════════════════════════════════════════
//  LOOP
// ═══════════════════════════════════════════════════════════

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    wifiConectado = false;
    if (millis() - ultimoIntentoReconexion >= reconexionEsperaMs) {
      ultimoIntentoReconexion = millis();
      reconexionEsperaMs *= 2;
      if (reconexionEsperaMs > 60000) reconexionEsperaMs = 60000;
      conectarWiFi();
    }
    return;
  }

  if (!wifiConectado) {
    wifiConectado = true;
    reconexionEsperaMs = 1000;
    ultimaConsulta = 0;
  }

  if (millis() - ultimaConsulta >= INTERVALO_CONSULTA_MS) {
    realizarConsulta();
    ultimaConsulta = millis();
  }
}
