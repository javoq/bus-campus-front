/*
 * Prueba minima de LCD 1602 (modo 4 bits) - sin WiFi ni Supabase.
 * Sirve para descartar si el problema es de wiring/hardware del LCD
 * o del sketch principal (lcd_completo).
 *
 * Mismo pinout que lcd_completo.ino:
 *   RS -> GPIO 19   E  -> GPIO 23
 *   D4 -> GPIO 18   D5 -> GPIO 5
 *   D6 -> GPIO 26   D7 -> GPIO 27
 *   RW -> GND (fijo)
 */

#include <LiquidCrystal.h>

LiquidCrystal lcd(19, 23, 18, 5, 26, 27);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("[TEST] Iniciando LCD...");

  lcd.begin(16, 2);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("HOLA MUNDO");
  lcd.setCursor(0, 1);
  lcd.print("Prueba LCD OK");

  Serial.println("[TEST] Texto enviado al LCD.");
}

void loop() {
  // Parpadeo de cursor visible cada segundo para confirmar
  // que el ESP32 sigue vivo y mandando datos al LCD.
  static bool on = true;
  static unsigned long ultimo = 0;
  if (millis() - ultimo >= 1000) {
    ultimo = millis();
    on = !on;
    lcd.setCursor(15, 1);
    lcd.print(on ? "*" : " ");
    Serial.println("[TEST] tick");
  }
}
