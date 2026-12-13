#pragma once
// Readings that arrive from another board instead of a probe wired to this one: the DAVA-Sensors
// ESP32 (DS18B20 + pH) talks Bluetooth to the laptop bridge (tools/usb_bridge.py --sensors), which
// pushes each reading here with POST /api/sensors/push?temp=..&ph=..
// Used automatically when no local probe is found (see HardwareFactory.h). A value older than
// kFreshMs counts as missing, so a dead link shows up as "no reading", never as a stale number.

#include <Arduino.h>
#include "Sensors.h"

struct RemoteFeed {
  static constexpr uint32_t kFreshMs = 5000;
  volatile float temp = NAN;
  volatile float ph = NAN;
  volatile uint32_t tempAt = 0;
  volatile uint32_t phAt = 0;

  void pushTemp(float v) { temp = v; tempAt = millis() | 1; }
  void pushPh(float v) { ph = v; phAt = millis() | 1; }
  static bool fresh(uint32_t at) { return at != 0 && millis() - at < kFreshMs; }
};

inline RemoteFeed& remoteFeed() {
  static RemoteFeed feed;
  return feed;
}

class RemoteTemperatureSensor : public ITemperatureSensor {
 public:
  bool begin() override { return true; }
  bool read(float& celsius) override {
    if (!present()) return false;
    celsius = remoteFeed().temp;
    return true;
  }
  const char* name() const override { return "bluetooth (DAVA-Sensors)"; }
  bool present() const override { return RemoteFeed::fresh(remoteFeed().tempAt); }
};

class RemotePhSensor : public IPhSensor {
 public:
  bool begin() override { return true; }
  bool read(float& ph) override {
    if (!present()) return false;
    ph = remoteFeed().ph;
    return true;
  }
  const char* name() const override { return "bluetooth (DAVA-Sensors)"; }
  bool present() const override { return RemoteFeed::fresh(remoteFeed().phAt); }
};
