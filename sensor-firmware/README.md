# Sensor board firmware (DAVA-Sensors)

Arduino sketch for the **second ESP32**, which reads the drum's sensors and sends them over Bluetooth
Classic as **`DAVA-Sensors`**. The bridge (`tools/usb_bridge.py --sensors <addr>`) reads it and pushes
temperature and pH to the tumbler controller. Wiring is in [docs/COMPONENTS.md](../docs/COMPONENTS.md#sensor-board-esp32).

| Sensor | Pin |
|---|---|
| DS18B20 temperature (4.7 kΩ pull-up to 3.3 V) | GPIO 4 |
| pH board analog out (Atlas Surveyor) | GPIO 33 |
| Hall sensor analog out (optional) | GPIO 14 |

It reads once a second and prints the same lines over **USB serial (115200)** and **Bluetooth**.

## Build and flash

Board: **ESP32 Dev Module** (`esp32:esp32:esp32`), Espressif ESP32 core **3.x**. Libraries: **OneWire**
and **DallasTemperature**.

With [arduino-cli](https://arduino.github.io/arduino-cli/latest/installation/):

```bash
arduino-cli config init --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install OneWire DallasTemperature

esptool read-mac        # make sure it's the sensor board (…:26:ec:ec), not the tumbler (…:26:82:10)

arduino-cli compile --fqbn esp32:esp32:esp32 sensor-firmware/dava_sensors
arduino-cli upload  --fqbn esp32:esp32:esp32 -p /dev/ttyUSB0 sensor-firmware/dava_sensors
arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
```

With the Arduino IDE: open `sensor-firmware/dava_sensors/dava_sensors.ino`, choose
**Tools → Board → ESP32 Dev Module** and the right port, then **Upload**.

**Don't erase the whole flash** ("Erase All Flash Before Sketch Upload" off, no `esptool erase-flash`).
The pH calibration is saved in flash (Preferences namespace `sensors`) and a normal upload keeps it.

After reflashing, the laptop's Bluetooth pairing may go stale. Run `bluetoothctl remove <addr>`, then pair and trust again.

## Serial / Bluetooth commands

Send a line (newline ending) from the Serial Monitor or a Bluetooth serial terminal:

| Command | What it does |
|---|---|
| `cal7` | Probe in **pH 7** buffer: save the current voltage as pH 7 |
| `cal4` | Probe in **pH 4** buffer: save the current voltage as pH 4 |
| `hallzero` | Save the current Hall reading as zero (also done automatically at every boot) |
| `csv` | Toggle CSV output |
| `show` | Print the saved calibration |
| `reset` | Restore default calibration |
| `help` | List commands |

Calibrate pH with `cal7` first, rinse the probe, then `cal4`.
