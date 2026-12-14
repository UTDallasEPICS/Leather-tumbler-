# Components list

What the bench rig is built from, and how it's wired. Items marked **(confirm)** have no exact part
number recorded yet. Fill them in when you check the hardware.

---

## Electronics

| # | Component | Qty | Used for | Notes |
|---|---|---|---|---|
| 1 | ESP32 DevKit (ESP32-WROOM-32 / ESP32-D0WD, CP2102 USB) | 1 | **Tumbler controller** ("DAVA-Tumbler") | Runs `firmware/`. Bluetooth name `DAVA-Tumbler`. |
| 2 | ESP32 DevKit (ESP32-D0WD-V3, CP2102 USB) | 1 | **Sensor board** ("DAVA-Sensors") | Reads temperature, pH and (optional) Hall. Sends over Bluetooth. Sketch: [`sensor-firmware/dava_sensors`](../sensor-firmware/README.md). |
| 3 | Cytron **MD20A** motor driver | 1 | Drives the drum motor | 6–30 V, 20 A. PWM + DIR inputs, 3.3 V logic OK. The MD13S also works. |
| 4 | 24 V DC gearmotor **(confirm model)** | 1 | Turns the drum | |
| 5 | 24 V DC power supply, **≥10 A** **(confirm model)** | 1 | Motor power | Must handle the motor's start-up surge. |
| 6 | DS18B20 temperature probe (waterproof) | 1 | Liquor temperature | 1-Wire. |
| 7 | 4.7 kΩ resistor | 1 | DS18B20 pull-up | Data to 3.3 V. |
| 8 | Atlas Scientific Surveyor analog pH board | 1 | pH signal conditioning | Analog output to the sensor ESP32. |
| 9 | pH probe with SMA connector **(confirm model)** | 1 | Liquor pH | Calibrate with pH 7 and pH 4 buffers. |
| 10 | pH 4.00 and 7.00 buffer solutions | 1 each | Calibration | |
| 11 | Analog Hall-effect sensor **(confirm model)** | 1 | Drum position/lid magnet (optional) | Not wired yet. |
| 12 | 10 kΩ resistor | 1–2 | Pull-down on motor PWM (recommended) | Keeps the motor off while the ESP32 boots. |
| 13 | USB **data** cables (micro-USB / USB-C to match boards) | 2 | Flashing, USB bridge | Charge-only cables won't work. |
| 14 | Hook-up wire, terminal blocks, enclosure | | | Keep the motor wiring apart from the sensor wiring. |

## Computers and devices

| Component | Used for | Notes |
|---|---|---|
| Laptop with Bluetooth (Linux tested) | Bridge, app, inspection model, flashing | Bluetooth bridge needs Linux. USB or Wi-Fi work on any OS. ~16 GB RAM to train the model. |
| Android phone or tablet (optional) | Running the APK | Connects over the controller's Wi-Fi hotspot. |
| Camera (phone camera is fine) | Inspection photos | Fixed, even lighting gives the best results. |

## Supported alternatives (firmware already handles these)

| Component | Driver setting | Pins |
|---|---|---|
| Shelly Pro 2 smart relay (Wi-Fi) | `shelly` | Network, default `10.3.141.50` |
| Single relay module | `relay` | GPIO 27, active-high |
| BTS7960 dual-PWM H-bridge | `hbridge` | RPWM GPIO 25, LPWM GPIO 26, R_EN/L_EN to 3.3 V |
| ADS1115 ADC + analog pH board on the **controller** | built in | SDA 21 / SCL 22, address 0x48, pH on A0 |
| DS18B20 on the **controller** | built in | GPIO 4 |

When the controller has no local probe, it uses the sensor board's readings (pushed by the bridge).

---

## Wiring

### Tumbler controller (ESP32 → Cytron MD20A)

| ESP32 | MD20A | Notes |
|---|---|---|
| GPIO **18** | PWM | Speed. 0 = brake. Add a 10 kΩ pull-down to GND. |
| GPIO **25** | DIR | HIGH = forward (MB LED), LOW = reverse (MA LED). |
| GND | GND | **Must be common** with the driver. |
| — | B+ / B- | 24 V supply + / - |
| — | M+ / M- | Motor. Swap to reverse the default direction. |

The bench rig uses GPIO 18/25. The firmware's generic default is 25/26, so set the pins in `secrets.h` or the setup portal.
The ESP32 never powers the motor. It only drives PWM and DIR.

### Sensor board (ESP32)

| Sensor | ESP32 pin | Power |
|---|---|---|
| DS18B20 data | GPIO **4** | 3.3 V, 4.7 kΩ pull-up data → 3.3 V |
| pH board analog out | GPIO **33** | 3.3 V |
| Hall sensor out (optional) | GPIO **14** | 3.3 V |

All logic is **3.3 V**. Don't feed 5 V into any ESP32 pin.

### Board identities

| Board | Wi-Fi MAC (`esptool read-mac`) | Bluetooth address |
|---|---|---|
| Tumbler controller | 70:4b:ca:26:82:10 | 70:4B:CA:26:82:12 |
| Sensor board | 70:4b:ca:26:ec:ec | 70:4B:CA:26:EC:EE |

Label the boards physically. They look identical.
