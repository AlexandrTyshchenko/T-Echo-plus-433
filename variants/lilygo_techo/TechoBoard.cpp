#include <Arduino.h>
#include <Wire.h>

#include "TechoBoard.h"

#ifdef LILYGO_TECHO

void TechoBoard::begin() {
  NRF52Board::begin();

  Wire.begin();

  // T-Echo Plus back panel: keep the buzzer and the haptic driver off until the UI uses them
  // (a floating buzzer pin can draw current)
#ifdef TECHO_PLUS_PIN_BUZZER
  pinMode(TECHO_PLUS_PIN_BUZZER, OUTPUT);
  digitalWrite(TECHO_PLUS_PIN_BUZZER, LOW);
#endif
#ifdef TECHO_PLUS_PIN_DRV_EN
  pinMode(TECHO_PLUS_PIN_DRV_EN, OUTPUT);
  digitalWrite(TECHO_PLUS_PIN_DRV_EN, LOW);
#endif

  pinMode(SX126X_POWER_EN, OUTPUT);
  digitalWrite(SX126X_POWER_EN, HIGH);
  delay(10);   // give sx1262 some time to power up
}

uint16_t TechoBoard::getBattMilliVolts() {
  int adcvalue = 0;

  analogReference(AR_INTERNAL_3_0);
  analogReadResolution(12);
  delay(10);

  // ADC range is 0..3000mV and resolution is 12-bit (0..4095)
  adcvalue = analogRead(PIN_VBAT_READ);
  // Convert the raw value to compensated mv, taking the resistor-
  // divider into account (providing the actual LIPO voltage)
  return (uint16_t)((float)adcvalue * REAL_VBAT_MV_PER_LSB);
}
#endif
