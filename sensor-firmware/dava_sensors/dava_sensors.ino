// DAVA Sensors: DS18B20 temperature, pH probe and analog Hall sensor, readable over USB serial
// AND over Bluetooth Classic serial as "DAVA-Sensors".
//
// Rebuilt on 2026-12-08 from the "ESP32 Sensor Monitor" firmware (compiled Nov 15) whose source was
// lost: same commands, same output, same saved calibration (Preferences "sensors": ph7, ph4).
// Backup of the original: ~/esp32-backups/sensor-esp32-2026-12-08.bin
//
// Commands (newline ending) work from the Serial Monitor or from a Bluetooth serial terminal:
//   cal7 / cal4 / hallzero / csv / show / reset / help

#include <BluetoothSerial.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <Preferences.h>

#define TEMP_PIN 4   // DS18B20 data (4.7k pull-up to 3V3)
#define PH_PIN 33    // pH board analog out "A" (ADC1; moved from D32 on 2026-12-09)
#define HALL_PIN 14  // Hall sensor analog out (ADC2: fine with Bluetooth, unusable with Wi-Fi)

static const char* BT_NAME = "DAVA-Sensors";

// pH: two-point calibration, voltage at pH 7 and at pH 4
static const float DEFAULT_PH7_V = 1.500;
static const float DEFAULT_PH4_V = 2.030;
// Hall: volts per gauss (matches the original: 1.055 V away from zero = 1172 G)
static const float HALL_V_PER_GAUSS = 0.0009;
static const float HALL_NO_MAGNET_G = 30.0;  // below this, report "no magnet"
static const uint32_t READ_EVERY_MS = 1000;
static const int ADC_SAMPLES = 20;

BluetoothSerial SerialBT;
OneWire oneWire(TEMP_PIN);
DallasTemperature tempSensor(&oneWire);
Preferences prefs;

float ph7V = DEFAULT_PH7_V;
float ph4V = DEFAULT_PH4_V;
float hallZeroV = 0;
bool csvMode = false;
bool tempFound = false;

// ---- output goes to both USB and Bluetooth ----
void out(const char* s) {
  Serial.print(s);
  if (SerialBT.hasClient()) SerialBT.print(s);
}
void outln(const char* s = "") {
  out(s);
  out("\r\n");
}
void outf(const char* fmt, ...) {
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  out(buf);
}

float readVolts(int pin) {
  uint32_t mv = 0;
  for (int i = 0; i < ADC_SAMPLES; i++) mv += analogReadMilliVolts(pin);
  return mv / (float)ADC_SAMPLES / 1000.0;
}

float phFromVolts(float v) {
  float slope = (4.0 - 7.0) / (ph4V - ph7V);
  return 7.0 + (v - ph7V) * slope;
}

void zeroHall() {
  hallZeroV = readVolts(HALL_PIN);
  outf("Hall zero set to %.3f V (keep magnets away while doing this)\r\n", hallZeroV);
}

void printHelp() {
  outln("Commands (type in Serial Monitor, newline ending):");
  outln("  cal7     - probe in pH 7 buffer, saves its voltage");
  outln("  cal4     - probe in pH 4 buffer, saves its voltage");
  outln("  hallzero - re-zero the Hall sensor (no magnet nearby)");
  outln("  csv      - toggle CSV output (for Serial Plotter / Excel)");
  outln("  show     - show current calibration");
  outln("  reset    - restore default pH calibration");
  outln("  help     - this list");
}

void saveCal(const char* label, const char* key, float& target) {
  target = readVolts(PH_PIN);
  prefs.putFloat(key, target);
  outf("Saved %s = %.3f V\r\n", label, target);
}

void handleCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();
  if (cmd.isEmpty()) return;
  if (cmd == "cal7") saveCal("pH 7", "ph7", ph7V);
  else if (cmd == "cal4") saveCal("pH 4", "ph4", ph4V);
  else if (cmd == "hallzero") zeroHall();
  else if (cmd == "csv") {
    csvMode = !csvMode;
    outln(csvMode ? "temp_c,ph,ph_v,hall_g,hall_v" : "CSV mode off");
  } else if (cmd == "show") outf("pH7 = %.3f V, pH4 = %.3f V, Hall zero = %.3f V\r\n", ph7V, ph4V, hallZeroV);
  else if (cmd == "reset") {
    ph7V = DEFAULT_PH7_V;
    ph4V = DEFAULT_PH4_V;
    prefs.putFloat("ph7", ph7V);
    prefs.putFloat("ph4", ph4V);
    outln("pH calibration reset to defaults");
  } else if (cmd == "help") printHelp();
  else outln("Unknown command. Type 'help'.");
}

// collect a line from a stream; run it when the newline arrives
void pollCommands(Stream& s, String& line) {
  while (s.available()) {
    char c = (char)s.read();
    if (c == '\n' || c == '\r') {
      if (line.length()) handleCommand(line);
      line = "";
    } else if (line.length() < 64) {
      line += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  SerialBT.enableSSP(false, false);  // no keypad, no display: "just works" pairing, no PIN or code to confirm
  SerialBT.begin(BT_NAME);

  analogReadResolution(12);
  analogSetPinAttenuation(PH_PIN, ADC_11db);
  analogSetPinAttenuation(HALL_PIN, ADC_11db);

  outln();
  outln("ESP32 Sensor Monitor Starting...");
  outf("Bluetooth: visible as '%s'\r\n", BT_NAME);
  outln("--------------------------------");

  tempSensor.begin();
  tempFound = tempSensor.getDeviceCount() > 0;
  outln(tempFound ? "Temperature sensor found" : "Temperature sensor NOT found");

  prefs.begin("sensors", false);
  ph7V = prefs.getFloat("ph7", DEFAULT_PH7_V);
  ph4V = prefs.getFloat("ph4", DEFAULT_PH4_V);

  zeroHall();
  outf("pH calibration: pH7 = %.3f V, pH4 = %.3f V\r\n", ph7V, ph4V);
  printHelp();
  outln("--------------------------------");
}

void loop() {
  static String usbLine, btLine;
  static uint32_t lastRead = 0;
  static bool btWasConnected = false;

  pollCommands(Serial, usbLine);
  pollCommands(SerialBT, btLine);

  // greet a new Bluetooth client so they know it's alive
  bool btNow = SerialBT.hasClient();
  if (btNow && !btWasConnected) {
    SerialBT.print("DAVA-Sensors connected. Type 'help' for commands.\r\n");
    Serial.println("Bluetooth client connected");
  } else if (!btNow && btWasConnected) {
    Serial.println("Bluetooth client disconnected");
  }
  btWasConnected = btNow;

  if (millis() - lastRead < READ_EVERY_MS) {
    delay(5);
    return;
  }
  lastRead = millis();

  tempSensor.requestTemperatures();
  float tempC = tempSensor.getTempCByIndex(0);
  bool tempOk = tempC != DEVICE_DISCONNECTED_C;
  if (!tempOk && tempSensor.getDeviceCount() == 0) tempSensor.begin();  // retry the bus

  float phV = readVolts(PH_PIN);
  float ph = phFromVolts(phV);
  bool phOk = ph >= 0 && ph <= 14;

  float hallV = readVolts(HALL_PIN);
  float gauss = (hallV - hallZeroV) / HALL_V_PER_GAUSS;
  const char* pole = fabs(gauss) < HALL_NO_MAGNET_G ? "no magnet" : (gauss < 0 ? "MAGNET: N pole" : "MAGNET: S pole");

  if (csvMode) {
    outf("%.2f,%.2f,%.3f,%.1f,%.3f\r\n", tempOk ? tempC : NAN, ph, phV, gauss, hallV);
    return;
  }

  if (tempOk) outf("Temperature | %.2f \xC2\xB0" "C\r\n", tempC);
  else outln("Temperature | ERROR - sensor not detected (retrying)");

  if (phOk) outf("pH          | %.2f  (%.3f V)\r\n", ph, phV);
  else outf("pH          | out of range - check probe/calibration  (%.3f V)\r\n", phV);

  outf("Hall        | %.1f G (%.2f mT)  %s  (%.3f V)\r\n", gauss, gauss / 10.0, pole, hallV);
  outln("--------------------------------");
}
