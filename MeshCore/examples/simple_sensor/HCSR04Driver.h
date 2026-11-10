#pragma once

#include <Arduino.h>

/**
 * @file HCSR04Driver.h
 * @brief Driver for the HC-SR04 ultrasonic distance sensor with microsecond pulse measurement
 *        and median filtering. Designed for event-driven LoRa mesh nodes.
 */
#define HCSR04_MAX_SAMPLES 7

class HCSR04Driver {
private:
  int _trigPin;
  int _echoPin;
  float _lastDistance;

public:
  HCSR04Driver(int trigPin = -1, int echoPin = -1)
      : _trigPin(trigPin), _echoPin(echoPin), _lastDistance(-1.0f) {}

  void begin() {
    if (_trigPin >= 0 && _echoPin >= 0) {
      pinMode(_trigPin, OUTPUT);
      digitalWrite(_trigPin, LOW);
      pinMode(_echoPin, INPUT);   // the Echo divider holds the pin low; a pull-down would load it further
    }
  }

  /**
   * @brief Median of several pings, rejecting single outliers and missed echoes.
   * @return Distance in cm, or -1.0f if fewer than a majority of pings returned an echo.
   */
  float readMedianCm(uint8_t samples = 5, uint16_t gapMs = 60) {
    float values[HCSR04_MAX_SAMPLES];
    if (samples > HCSR04_MAX_SAMPLES) samples = HCSR04_MAX_SAMPLES;

    uint8_t count = 0;
    for (uint8_t i = 0; i < samples; i++) {
      if (i > 0) delay(gapMs);
      float d = readDistanceCm();
      if (d < 0.0f) continue;

      uint8_t pos = count++;
      while (pos > 0 && values[pos - 1] > d) {
        values[pos] = values[pos - 1];
        pos--;
      }
      values[pos] = d;
    }

    _lastDistance = (count > samples / 2) ? values[count / 2] : -1.0f;
    return _lastDistance;
  }

  /**
   * @brief Reads distance from HC-SR04 in centimeters.
   * @param timeoutUs Maximum pulse measurement timeout in microseconds (default 30000us = ~5m).
   * @return Distance in cm (2.0 to 450.0 cm), or -1.0f if timeout / out of range.
   */
  float readDistanceCm(unsigned long timeoutUs = 30000) {
    if (_trigPin < 0 || _echoPin < 0) {
      return -1.0f;
    }

    pinMode(_trigPin, OUTPUT);
    digitalWrite(_trigPin, LOW);
    delayMicroseconds(4);

    // Send standard 10 microsecond trigger pulse
    digitalWrite(_trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(_trigPin, LOW);

    // Measure echo pulse duration using hardware cycle-accurate pulseIn
    unsigned long duration = pulseIn(_echoPin, HIGH, timeoutUs);
    if (duration == 0) {
      _lastDistance = -1.0f;
      return -1.0f;
    }

    // Speed of sound: 343 m/s = 0.0343 cm/us -> divided by 2 for round-trip = 0.01715 cm/us
    float dist = (float)duration * 0.01715f;
    if (dist >= 2.0f && dist <= 450.0f) {
      _lastDistance = dist;
      return dist;
    }

    _lastDistance = -1.0f;
    return -1.0f;
  }

  float getLastDistanceCm() const {
    return _lastDistance;
  }

  int getTrigPin() const { return _trigPin; }
  int getEchoPin() const { return _echoPin; }
};
