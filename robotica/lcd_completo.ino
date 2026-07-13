/*
 * Sistema completo: ESP32 DevKit V1 + LCD 1602 (modo 4 bits)
 * Muestra tiempo estimado de llegada (ETA) y proxima salida
 * consultando datos en tiempo real desde Supabase (REST API).
 *
 * Pinout LCD:
 *   RS -> GPIO 19   E  -> GPIO 23
 *   D4 -> GPIO 18   D5 -> GPIO 5
 *   D6 -> GPIO 26   D7 -> GPIO 27
 *   RW -> GND (fijo)
 *
 * Librerias necesarias (Arduino IDE > Administrar bibliotecas):
 *   - LiquidCrystal (viene por defecto)
 *   - ArduinoJson (by Benoit Blanchon)
 *   - WiFi.h y HTTPClient.h (incluidas en el core de ESP32)
 */

#include <LiquidCrystal.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ---------- CONFIGURACION: AJUSTA ESTOS VALORES ----------
const char* WIFI_SSID     = "TU_RED_WIFI";
const char* WIFI_PASSWORD = "TU_PASSWORD";

// URL de tu proyecto Supabase y su API key publica (anon key)
const char* SUPABASE_URL = "https://TU_PROYECTO.supabase.co";
const char* SUPABASE_KEY = "TU_ANON_KEY";

// Nombre de la tabla/vista y el bus que este paradero monitorea
const char* SUPABASE_TABLE = "eta_view";   // AJUSTAR al nombre real
const char* BUS_ID         = "bus_1";      // AJUSTAR al id real

const unsigned long INTERVALO_CONSULTA_MS = 10000; // cada 10s
// -----------------------------------------------------------

LiquidCrystal lcd(19, 23, 18, 5, 26, 27);
unsigned long ultimaConsulta = 0;

void setup() {
  Serial.begin(115200);
  lcd.begin(16, 2);

  lcd.setCursor(0, 0);
  lcd.print("Conectando WiFi");
  conectarWiFi();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Esperando datos");

  // Primera consulta inmediata
  consultarETA();
  ultimaConsulta = millis();
}

void loop() {
  // Reconexion automatica si se cae el WiFi
  if (WiFi.status() != WL_CONNECTED) {
    conectarWiFi();
  }

  // Consulta periodica no bloqueante
  if (millis() - ultimaConsulta >= INTERVALO_CONSULTA_MS) {
    consultarETA();
    ultimaConsulta = millis();
  }
}

void conectarWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi conectado. IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nNo se pudo conectar al WiFi.");
  }
}

void consultarETA() {
  if (WiFi.status() != WL_CONNECTED) {
    mostrarError("Sin WiFi");
    return;
  }

  HTTPClient http;

  // Ejemplo de query REST de Supabase: filtra por bus_id
  // AJUSTAR columnas/filtros segun tu esquema real en Supabase
  String url = String(SUPABASE_URL) + "/rest/v1/" + SUPABASE_TABLE +
               "?bus_id=eq." + BUS_ID + "&select=eta_minutos,proxima_salida";

  http.begin(url);
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);

  int codigoHttp = http.GET();

  if (codigoHttp == 200) {
    String respuesta = http.getString();
    procesarRespuesta(respuesta);
  } else {
    Serial.println("Error HTTP: " + String(codigoHttp));
    mostrarError("Error servidor");
  }

  http.end();
}

void procesarRespuesta(String json) {
  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, json);

  if (err) {
    Serial.println("Error parseando JSON");
    mostrarError("Error datos");
    return;
  }

  // Si no hay buses programados para hoy, la tabla devuelve un array vacio
  if (doc.size() == 0) {
    mostrarSinBuses();
    return;
  }

  int etaMinutos = doc[0]["eta_minutos"] | -1;
  const char* proximaSalida = doc[0]["proxima_salida"] | "--:--";

  actualizarLCD(etaMinutos, proximaSalida);
}

void actualizarLCD(int etaMinutos, const char* proximaSalida) {
  lcd.clear();

  lcd.setCursor(0, 0);
  if (etaMinutos >= 0) {
    lcd.print("Llega en " + String(etaMinutos) + " min");
  } else {
    lcd.print("ETA no disp.");
  }

  lcd.setCursor(0, 1);
  lcd.print("Sale: " + String(proximaSalida));
}

void mostrarSinBuses() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("No hay buses");
  lcd.setCursor(0, 1);
  lcd.print("disponibles hoy");
}

void mostrarError(const char* mensaje) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Error:");
  lcd.setCursor(0, 1);
  lcd.print(mensaje);
}
