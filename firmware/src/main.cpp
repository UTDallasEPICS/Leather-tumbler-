// DAVA Leather Tumbler controller: replaces the Raspberry Pi backend with a single ESP32.
//
// main.cpp only wires modules together:
//   core/      config, clock, drive state, reading history, runs
//   sensors/   temperature + pH drivers behind small interfaces
//   drive/     the motor/relay drivers behind one interface
//   net/       Wi-Fi, REST + WebSocket API, first-boot setup portal
//   services/  OTP / recovery phone, the once-a-second sensor loop
// Which hardware is used is decided in HardwareFactory.h from the saved config.

#include <Arduino.h>
#include <BluetoothSerial.h>
#include <esp_bt.h>
#include <memory>
#include "AppContext.h"
#include "HardwareFactory.h"
#include "core/Log.h"
#include "net/ApiServer.h"
#include "net/SerialBridge.h"
#include "net/ConfigPortal.h"
#include "net/WifiService.h"
#include "services/SensorLoop.h"

static constexpr int kBootButtonPin = 0;  // the BOOT button on the dev board

static AppConfig cfg;
static Clock clk;
static SystemState state;
static ReadingStore store;
static OtpService otp;
static RecoveryStore recovery;
static RunStore runs;
static WifiService wifi;
static SerialBridge usbBridge;
static SerialBridge btBridge;
static BluetoothSerial bt;
static Hardware hw;

static std::unique_ptr<AppContext> ctx;
static std::unique_ptr<ApiServer> api;
static std::unique_ptr<SensorLoop> sensorLoop;
static std::unique_ptr<ConfigPortal> portal;

static bool portalMode = false;

// Hold BOOT for 3 seconds right after power-up to forget the Wi-Fi and open the setup portal.
static bool bootButtonHeld() {
  pinMode(kBootButtonPin, INPUT_PULLUP);
  if (digitalRead(kBootButtonPin) != LOW) return false;
  uint32_t start = millis();
  while (digitalRead(kBootButtonPin) == LOW) {
    if (millis() - start >= 3000) return true;
    delay(20);
  }
  return false;
}

static void startPortal() {
  portalMode = true;
  portal.reset(new ConfigPortal(cfg));
  portal->begin();
}

static bool btUp = false;

// Pair with cfg.btName, then rfcomm bind (see tools/usb_bridge.py).
static bool startBluetooth() {
  if (!cfg.bluetooth) return false;
  esp_bt_controller_mem_release(ESP_BT_MODE_BLE);  // Classic only; hand the BLE memory back
  if (!bt.begin(cfg.btName)) {
    LOG("bt: could not start Bluetooth");
    return false;
  }
  LOG("bt: visible as '%s'", cfg.btName.c_str());
  return true;
}

void setup() {
  Serial.setRxBufferSize(4096);  // requests from the USB bridge arrive here
  Serial.begin(115200);
  delay(200);
  LOG("DAVA Leather Tumbler controller %s", DAVA_FW_VERSION);

  cfg.load();
  state.begin();  // boots stopped; cycles come back from flash

  // Bring the drive up first so its pins are in the safe (stopped) state while Wi-Fi connects.
  hw = buildHardware(cfg);

  // Bluetooth first: its stack needs a large block of RAM, which is gone once Wi-Fi and the web
  // server are up (bta_sys_init then crashes on a null allocation).
  btUp = startBluetooth();

  if (bootButtonHeld()) {
    LOG("BOOT held: forgetting Wi-Fi");
    cfg.clearWifi();
  }

  // Bluetooth-only only if Bluetooth really came up; otherwise fall back to the hotspot / Wi-Fi /
  // setup portal so the board can still be reached without a USB cable.
  const bool btOnly = btUp && cfg.btOnly;
  if (cfg.btOnly && !btUp) LOG("Bluetooth failed to start: ignoring Bluetooth-only, using Wi-Fi");

  bool networkUp = false;
  if (btOnly) networkUp = wifi.startIdle();
  else if (cfg.hotspot) networkUp = wifi.startHotspot(cfg);
  else if (cfg.hasNetwork()) networkUp = wifi.connectStation(cfg);
  if (!networkUp) {
    startPortal();
    return;
  }

  clk.begin(cfg.timezone);
  if (!btOnly) wifi.startMdns(cfg);

  // A controller that reboots mid-run must not leave a networked relay switched on.
  hw.drive->stop();

  otp.configure(cfg);
  runs.begin();
  ctx.reset(new AppContext{cfg, state, store, clk, hw, otp, recovery, runs});
  api.reset(new ApiServer(*ctx));
  api->begin();
  sensorLoop.reset(new SensorLoop(*ctx, *api));

  // the same API over the USB cable, for a computer that stays on its own Wi-Fi (tools/usb_bridge.py)
  usbBridge.begin(cfg.port, Serial, "usb");
  // and over Bluetooth Classic serial (started earlier, see startBluetooth)
  if (btUp) btBridge.begin(cfg.port, bt, "bt");
  api->setFrameSink([](const String& f) {
    usbBridge.push(f);
    btBridge.push(f);
  });

  if (btOnly) LOG("ready: Bluetooth only, as '%s'", cfg.btName.c_str());
  else LOG("ready: http://%s:%u", deviceIp().c_str(), (unsigned)cfg.port);
  LOG("heap: %u free, largest block %u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
}

void loop() {
  if (portalMode) {
    portal->loop();
    delay(10);
    return;
  }
  wifi.loop();
  sensorLoop->tick();
  api->loop();
  delay(5);
}
