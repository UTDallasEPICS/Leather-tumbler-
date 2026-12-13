#pragma once
// HTTP + WebSocket server. Same routes, same JSON, same port as the Python backend it replaces,
// so the app talks to the ESP32 without any change:
//
//   GET  /api/system/state            POST /api/system/start | stop | reset-cycles | clear-logs
//   GET  /api/system/relay-status     GET  /api/readings/history?limit=
//   GET  /api/recovery/phone          PUT  /api/recovery/phone
//   POST /api/auth/otp/request        POST /api/auth/otp/verify
//   GET  /api/runs?since=&limit=      POST /api/runs | /api/runs/import | /api/runs/<id>/override
//   PUT  /api/runs/<id>               (the contract is at the top of lib/runs-api.ts in the app)
//   WS   /ws   (server push: system_state, temperature, ph, logs_cleared, run_updated)
//
// Extras the app's drum controls use (older apps ignore them):
//   GET /api/system/info   GET /api/system/motor-status
//   POST /api/system/speed {percent}   POST /api/system/direction {direction}
//   POST /api/system/start?forMs=N    stop by itself after N ms (a recipe step's countdown)
//   system_state frames also carry speed, direction, supportsSpeed, supportsDirection, stopInMs

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include "../AppContext.h"
#include "../core/Mutex.h"

class ApiServer {
 public:
  explicit ApiServer(AppContext& ctx);

  void begin();
  void loop();  // housekeeping for dead WebSocket clients

  void broadcastState();
  void broadcastReading(const char* type, const Reading& r);
  void broadcastRun(const RunChange& change);
  // also receives every WebSocket frame (the USB and Bluetooth bridges copy them out)
  void setFrameSink(void (*sink)(const String&)) { sink_ = sink; }

 private:
  static constexpr uint32_t kStopRetryMs = 2000;  // a timed stop the drive did not confirm is retried this often
  void setupCors();
  void routeSystem();
  void routeMotor();
  void routeReadings();
  void routeRecovery();
  void routeAuth();
  void routeRuns();
  void routeStatusPage();

  void handleDrive(AsyncWebServerRequest* req, bool on);
  void pushAll(const String& frame);
  void fillState(JsonDocument& doc);
  void fillMotor(JsonVariant doc);
  String stateFrame();

  void sendRun(AsyncWebServerRequest* req, int code, JsonVariantConst run);
  void sendRunError(AsyncWebServerRequest* req, int code, const char* error, const String& stored = String());
  void replyRun(AsyncWebServerRequest* req, const RunResult& r, JsonVariantConst run, int okCode);

  static void sendJson(AsyncWebServerRequest* req, int code, const JsonDocument& doc);
  static void sendMessage(AsyncWebServerRequest* req, int code, bool success, const char* message);

  AppContext& c_;
  volatile uint32_t stopAtMs_ = 0;  // millis() when a timed start ends; 0 = no deadline
  Mutex driveMu_;                    // drive commands + the deadline (web task vs loop task)
  void (*sink_)(const String&) = nullptr;
  AsyncWebServer server_;
  AsyncWebSocket ws_;
};
