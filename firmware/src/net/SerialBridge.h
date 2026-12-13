#pragma once
// The same API over the USB cable, for a computer that can't join the tumbler's Wi-Fi. A bridge on
// that computer (tools/usb_bridge.py) serves the usual http://localhost:8765 and passes each request
// through here; we replay it against our own web server on 127.0.0.1, so every route behaves exactly
// as it does over Wi-Fi. WebSocket frames are copied out too.
//
// The same class also runs over Bluetooth Classic serial (BluetoothSerial is a Stream too): pair
// the laptop with the board, bind /dev/rfcomm0, and run the bridge with --port /dev/rfcomm0.
//
// One JSON object per line, mixed in with the normal log lines (the bridge skips anything else):
//   in:  {"i":7,"m":"POST","p":"/api/system/start?forMs=60000","b":""}
//   out: {"i":7,"s":200,"b":"{...response body...}"}
//   out: {"w":"{...a WebSocket frame...}"}
// Each line goes out in one write, which the UART driver keeps whole even with LOG() on other tasks.

#include <ArduinoJson.h>
#include <WiFi.h>
#include "../core/Log.h"

class SerialBridge {
 public:
  // tag names the link in the log and the task, e.g. "usb" or "bt"
  bool begin(uint16_t port, Stream& io, const char* tag) {
    port_ = port;
    io_ = &io;
    tag_ = tag;
    ready_ = xTaskCreatePinnedToCore(&SerialBridge::taskEntry, tag, 8192, this, 1, nullptr, 1) == pdPASS;
    if (ready_) LOG("%s: API bridge ready (tools/usb_bridge.py)", tag_);
    else LOG("%s: bridge task not started (free heap %u, largest block %u)", tag_, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    return ready_;
  }

  // a WebSocket frame, copied to the computer (dropped while nobody has spoken to us)
  void push(const String& frame) {
    if (!ready_ || !active_) return;
    JsonDocument doc;
    doc["w"] = frame;
    writeLine(doc);
  }

 private:
  static void taskEntry(void* self) { static_cast<SerialBridge*>(self)->run(); }

  void run() {
    String line;
    line.reserve(1024);
    for (;;) {
      while (io_->available()) {
        char ch = (char)io_->read();
        if (ch == '\n') {
          if (line.length() && line[0] == '{') handle(line);
          line = "";
        } else if (line.length() < kMaxLine) {
          line += ch;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(5));
    }
  }

  void handle(const String& line) {
    JsonDocument req;
    if (deserializeJson(req, line)) return;
    active_ = true;
    long id = req["i"] | -1L;
    String method = req["m"] | "GET";
    String path = req["p"] | "/";
    String body = req["b"] | "";

    String reply;
    int code = loopback(method, path, body, reply);

    JsonDocument out;
    out["i"] = id;
    out["s"] = code > 0 ? code : 502;
    out["b"] = code > 0 ? reply : String("{\"detail\":\"controller did not answer\"}");
    writeLine(out);
    if (path.startsWith("/api/system/") && !path.startsWith("/api/system/state") && !path.startsWith("/api/system/info"))
      LOG("%s: %s %s -> %d", tag_, method.c_str(), path.c_str(), code);
  }

  // One HTTP/1.1 request to our own server on 127.0.0.1, "Connection: close". Handles both a
  // Content-Length body and a chunked one (GET /api/runs streams its list), and knows exactly where
  // the reply ends, so nothing waits on a timeout. Returns the status code, or -1.
  int loopback(const String& method, const String& path, const String& body, String& reply) {
    WiFiClient c;
    c.setTimeout(10);  // seconds, for readStringUntil / readBytes
    if (!c.connect(IPAddress(127, 0, 0, 1), port_, 3000)) return -1;
    String head = method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n";
    if (body.length()) head += "Content-Type: application/json\r\nContent-Length: " + String(body.length()) + "\r\n";
    head += "\r\n";
    c.print(head);
    if (body.length()) c.print(body);

    String status = c.readStringUntil('\n');  // HTTP/1.1 200 OK
    int sp = status.indexOf(' ');
    if (sp < 0) return -1;
    int code = status.substring(sp + 1).toInt();

    long length = -1;
    bool chunked = false;
    for (;;) {
      String h = c.readStringUntil('\n');
      h.trim();
      if (h.isEmpty()) break;
      String lower = h;
      lower.toLowerCase();
      if (lower.startsWith("content-length:")) length = h.substring(15).toInt();
      if (lower.startsWith("transfer-encoding:") && lower.indexOf("chunked") > 0) chunked = true;
    }

    if (chunked) {
      for (;;) {
        String sizeLine = c.readStringUntil('\n');
        long n = strtol(sizeLine.c_str(), nullptr, 16);
        if (n <= 0) break;
        appendBytes(c, reply, n);
        c.readStringUntil('\n');  // CRLF after the chunk
      }
    } else if (length >= 0) {
      appendBytes(c, reply, length);
    } else {
      while (c.connected() || c.available()) appendBytes(c, reply, c.available() ? c.available() : 1);
    }
    c.stop();
    return code;
  }

  static void appendBytes(WiFiClient& c, String& out, long n) {
    char buf[256];
    while (n > 0) {
      size_t got = c.readBytes(buf, (size_t)min<long>(n, sizeof buf));
      if (got == 0) return;  // timed out
      out.concat(buf, got);
      n -= got;
    }
  }

  void writeLine(const JsonDocument& doc) {
    String s;
    serializeJson(doc, s);
    s += '\n';
    io_->write((const uint8_t*)s.c_str(), s.length());
  }

  static constexpr size_t kMaxLine = 40 * 1024;  // a full run is about 6 KB, requests are capped at 32 KB
  uint16_t port_ = 8765;
  Stream* io_ = nullptr;
  const char* tag_ = "usb";
  volatile bool ready_ = false;
  volatile bool active_ = false;
};
