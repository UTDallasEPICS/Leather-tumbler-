# DAVA Leather Tumbler (UT Dallas EPICS)

An app and controller for a leather-tanning drum. An **ESP32** turns the drum motor and serves a REST +
WebSocket API. A second **ESP32 sensor board** measures temperature and pH. The **Next.js app** (in a
browser, or installed as an Android APK) runs recipes step by step, drives the drum, records readings
for each stage, and checks photos of the finished leather with a **defect model**.

```
 App (browser on a laptop, or the Android APK)
   │  http://<controller>:8765/api/*   REST
   │  ws://<controller>:8765/ws        live state + readings
   ▼
 DAVA-Tumbler ESP32 (firmware/)  ── motor driver (Cytron MD20A: PWM GPIO18, DIR GPIO25)
   ▲  reached over Wi-Fi hotspot, USB cable, or Bluetooth (through tools/usb_bridge.py)
   │
 DAVA-Sensors ESP32  ── temperature + pH, relayed to the tumbler by the bridge
 
 Inspection server (vision/service.py, :8770)  ── PatchCore defect model, used by the Inspection page
```

**Guides:** [User guide](docs/USER_GUIDE.md) (using the app) · [Troubleshooting](docs/TROUBLESHOOTING.md) ·
[Components and wiring](docs/COMPONENTS.md)

**Contents:** [Quick start](#quick-start-run-everything-again) ·
[First-time setup](#first-time-setup) · [Connecting to the controller](#connecting-the-app-to-the-controller) ·
[Inspection model](#inspection-defect-model) · [Android APK](#android-apk) · [Troubleshooting](#troubleshooting) ·
[How runs work](#how-runs-work) · [Repo map](#repo-map) · [Legacy Raspberry Pi backend](#legacy-raspberry-pi-backend)

---

## Quick start (run everything again)

Already set up once? Power on both ESP32 boards, then open **three terminals** at the repo root.

**Terminal 1: bridge to the controller over Bluetooth** (Linux)

```bash
.venv-bridge/bin/python tools/usb_bridge.py --bt 70:4B:CA:26:82:12 --sensors 70:4B:CA:26:EC:EE
```

Wait for `connected to controller over bluetooth` and `sensors: connected to DAVA-Sensors`.
Using the USB cable instead? Run `.venv-bridge/bin/python tools/usb_bridge.py` with no arguments; it finds the port by itself.

**Terminal 2: the app**

```bash
npm run dev
```

Open <http://localhost:3000>. The default PIN is `0000`.

**Terminal 3 (optional): the inspection model**

```bash
cd vision && .venv/bin/python service.py
```

**In the app, first time only:** go to **Connection** and set **Server IP** to `localhost` and port to `8765`.
Turn **Demo Mode off**, then **Save Settings**.
For the model, set **Inspection server** to `localhost`, port `8770`.

Check that it's alive:

```bash
curl http://localhost:8765/api/system/state    # {"active":false,"cycles":0,"speed":70,...}
curl http://localhost:8765/api/system/info     # firmware, free heap, sensor drivers
```

---

## First-time setup

Tested on Fedora Linux. macOS and Windows work for the app, firmware and model. The Bluetooth bridge
(`--bt`) uses Linux Bluetooth sockets, so use the USB cable or the Wi-Fi hotspot on other systems.

### 1. Prerequisites

| Tool | Why | Check |
|---|---|---|
| Node.js 20+ and npm | the app | `node -v` |
| Python 3.12 | bridge, inspection server | `python3.12 --version` |
| Git | | `git --version` |
| Android Studio / SDK (optional) | building the APK | |

### 2. Get the code and install the app

```bash
git clone -b main-v3 https://github.com/UTDallasEPICS/Leather-tumbler-.git
cd Leather-tumbler-
npm install
```

### 3. Python environment for the bridge

```bash
python3 -m venv .venv-bridge
.venv-bridge/bin/pip install "fastapi>=0.110" "uvicorn[standard]>=0.29" pyserial
```

### 4. Flash the tumbler controller (once per board)

Install PlatformIO into its own environment:

```bash
python3 -m venv ~/.platformio-venv
~/.platformio-venv/bin/pip install platformio esptool
```

Create the per-board defaults file. It is git-ignored, so passwords never reach GitHub:

```bash
cp firmware/include/secrets.example.h firmware/include/secrets.h
```

Edit `firmware/include/secrets.h`. For the bench rig (MD20A motor driver, Bluetooth only), uncomment:

```c
#define DEFAULT_DRIVE "pwmdir"
#define DEFAULT_MD_PWM_PIN 18
#define DEFAULT_MD_DIR_PIN 25
#define DEFAULT_SPEED 70
#define DEFAULT_BLUETOOTH true
#define DEFAULT_BT_NAME "DAVA-Tumbler"
#define DEFAULT_BT_ONLY true      // Bluetooth Classic and Wi-Fi don't both fit in the ESP32's RAM
```

Want the Wi-Fi hotspot instead? Leave the three Bluetooth lines commented, and set `DEFAULT_HOTSPOT`,
`DEFAULT_AP_SSID` and `DEFAULT_AP_PASS`.

Plug the tumbler ESP32 in over USB. **Check it's the right board first**, because the sensor board looks the same:

```bash
~/.platformio-venv/bin/esptool read-mac              # the tumbler is 70:4b:ca:26:82:10
```

Flash it:

```bash
cd firmware
~/.platformio-venv/bin/pio run -t upload --upload-port /dev/ttyUSB0
~/.platformio-venv/bin/pio device monitor            # optional: serial log at 115200 baud (Ctrl+C to quit)
cd ..
```

If upload fails with "Failed to connect", hold the **BOOT** button while it says `Connecting...`.
If you can't open `/dev/ttyUSB0`, run `sudo usermod -aG dialout $USER`, then log out and back in.
Wiring, pins and the first-boot setup portal are in [firmware/README.md](firmware/README.md).
The sensor board has its own Arduino sketch: see [sensor-firmware/README.md](sensor-firmware/README.md).

### 5. Pair the boards over Bluetooth (Linux, once)

```bash
bluetoothctl power on
bluetoothctl --timeout 20 scan on        # wait until DAVA-Tumbler and DAVA-Sensors appear
bluetoothctl pair 70:4B:CA:26:82:12      # DAVA-Tumbler
bluetoothctl trust 70:4B:CA:26:82:12
bluetoothctl pair 70:4B:CA:26:EC:EE      # DAVA-Sensors
bluetoothctl trust 70:4B:CA:26:EC:EE
```

Your boards' addresses may differ. Use the ones `scan on` prints, in the pair commands and in the bridge command.
Pair only, and don't press "Connect" in the desktop Bluetooth settings: the bridge opens the link itself.
After reflashing or erasing a board, run `bluetoothctl remove <addr>` and pair it again.

Then follow the [Quick start](#quick-start-run-everything-again).

---

## Connecting the app to the controller

Pick one way. The app only ever needs a **Server IP** and a port.

| Link | Command | App Server IP |
|---|---|---|
| **Bluetooth** (bench rig, Linux) | `.venv-bridge/bin/python tools/usb_bridge.py --bt <tumbler-addr> --sensors <sensors-addr>` | `localhost` |
| **USB cable** | `.venv-bridge/bin/python tools/usb_bridge.py` | `localhost` |
| **ESP32 hotspot** | join the board's Wi-Fi (e.g. `Tumbler-Iot`) | `10.3.141.1` |
| **Existing Wi-Fi** | set `DEFAULT_WIFI_SSID/PASS` in `secrets.h` | the IP the serial log prints |

The bridge (`tools/usb_bridge.py`) serves the controller's own API at `http://localhost:8765`. It
forwards each request down the cable or Bluetooth link, and the ESP32 replays it on its own web server
(`firmware/src/net/SerialBridge.h`). It reconnects by itself if the board resets. With `--sensors` it also
reads the DAVA-Sensors board and pushes temperature and pH to the tumbler (`POST /api/sensors/push`).
Readings count as stale after 5 s.

To stop the bridge, press `Ctrl+C` in its terminal.

---

## Inspection (defect model)

The **Inspection** page checks photos of the leather with a PatchCore anomaly model. It shows how
accurate the model is and which defects people confirm, and links them to each run's temperature and pH.
The model runs on a laptop (`vision/service.py`, port 8770), not on the ESP32.

**If the server isn't running**, the page still works: it shows sample results (real model output on
public MVTec leather photos) with an "Inspection server offline" banner. It switches to the live model by
itself within 15 s of the server starting.

### Set up and train (once per machine, about 10 min on a fast CPU)

```bash
cd vision
uv venv --python 3.12 .venv                   # or: python3.12 -m venv .venv
uv pip install --python .venv -r requirements-train.txt
```

Download the **MVTec AD leather** set from <https://www.mvtec.com/company/research/datasets/mvtec-ad/downloads>
and extract it so you have `vision/datasets/MVTecAD/leather/{train,test,ground_truth}`. Then:

```bash
.venv/bin/python train.py mvtec --root datasets/MVTecAD --out models/mvtec-leather
.venv/bin/python evaluate.py models/mvtec-leather
.venv/bin/python service.py                   # http://0.0.0.0:8770
```

The trained model (about 250 MB) is git-ignored. Copy `vision/models/mvtec-leather/` from a teammate's machine to skip training.
Only running the server (no training)? `pip install -r requirements.txt` is enough, with no PyTorch.
More detail, including retraining on our own photos: [vision/README.md](vision/README.md).

---

## Android APK

```bash
npm run build
npx cap sync android
cd android && ANDROID_HOME=~/Android/Sdk ./gradlew assembleDebug && cd ..
# APK: android/app/build/outputs/apk/debug/app-debug.apk
```

Install it on a connected phone with `cd android && ./gradlew installDebug`. On the phone, set
**Server IP** to the controller's address. Use `10.3.141.1` on the hotspot, since `localhost` only works on the laptop running the bridge.

---

## Troubleshooting

The most common fixes are below. The full guide is [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).

| Symptom | Fix |
|---|---|
| App says Disconnected | Is the bridge running and showing `connected`? Is Server IP `localhost`, port `8765`, with Demo Mode **off** and saved? |
| Bridge: `Host is down` / keeps retrying | Board is off, out of range, or still booting. Power-cycle it; the bridge reconnects by itself. |
| Bridge: Bluetooth connect fails after a reflash | `bluetoothctl remove <addr>`, then pair and trust again. |
| Saving a run fails (400 / 504) over Bluetooth | Update `tools/usb_bridge.py`: the ESP32's Bluetooth receive buffer is 512 bytes, so the bridge must send in 256-byte chunks (fixed in this version). |
| Very large requests (over ~3 KB) get 502 | Known limit of the on-board replay while Bluetooth uses most of the RAM. Normal runs are about 1 KB. |
| Temperature/pH not updating | Readings are only recorded while the drum is running. Check the bridge shows `sensors: connected`. |
| Inspection shows "server offline" | Start `vision/.venv/bin/python service.py`, and set Inspection server to `localhost:8770`. |
| USB port moved (`ttyUSB0` → `ttyUSB1`) | The bridge finds the port itself. For flashing, check with `ls /dev/ttyUSB*`. |
| Flashed the wrong board | Always run `esptool read-mac` first. The tumbler and sensor boards look identical. |
| Old UI after rebuilding | Clear site data (the service worker caches the bundle), or hard reload. |
| Forgot the app PIN | Default is `0000`. Reset it under Account, or clear the site's local storage. |

---

## How runs work

A run is one batch of hides taken through the recipe step by step. The drum follows each step's timer
(`lib/recipe-drive.ts`). Runs live on the controller, so every phone and laptop pointed at it shares the
same runs and history, and only one run per tumbler can be active. The controller also adds up
temperature and pH for each stage while the drum turns.

Each device keeps a copy, so the app works offline and syncs when the controller is back. If two devices
start a run on the same tumbler offline, the first to reach the controller wins. The other is kept as
**overridden**. The API is described at the top of [lib/runs-api.ts](lib/runs-api.ts).

| Status line | Meaning |
|---|---|
| Saved on the tumbler | up to date |
| Offline · changes will sync | waiting for the controller |
| Updated on another device | someone else just changed it |
| Saved on this device only | controller firmware predates shared runs; flash the current firmware |

Demo Mode runs stay on the device and never reach a controller.

---

## Repo map

| Path | What |
|---|---|
| [app/](app/) | Next.js pages (dashboard, tumbler, run, analytics, inspection, settings, account) |
| [components/](components/) | React components (shadcn/ui) |
| [lib/](lib/) | App state and API clients: [dashboard-context.tsx](lib/dashboard-context.tsx), [api.ts](lib/api.ts), [runs-api.ts](lib/runs-api.ts), [recipe-drive.ts](lib/recipe-drive.ts), [use-vision.ts](lib/use-vision.ts) |
| [firmware/](firmware/) | ESP32 tumbler controller (PlatformIO): motor drive, API, run storage, USB/Bluetooth bridge |
| [sensor-firmware/](sensor-firmware/README.md) | Sensor board sketch (DS18B20, pH, Hall over Bluetooth "DAVA-Sensors") |
| [tools/usb_bridge.py](tools/usb_bridge.py) | Serves the controller's API on localhost over USB or Bluetooth, and relays the sensor board |
| [vision/](vision/) | Defect model: training, evaluation, inspection server |
| [android/](android/) | Capacitor Android wrapper |
| [docs/](docs/) | User guide, troubleshooting, components and wiring |
| [backend/](backend/) | Legacy Raspberry Pi / FastAPI server (see below) |

**Stack:** Next.js 16 (static export), React 19, Tailwind v4, shadcn/Radix, Capacitor · ESP32 Arduino
(PlatformIO), ESPAsyncWebServer, ArduinoJson · Python FastAPI · Anomalib PatchCore + ONNX Runtime.

---

## Legacy Raspberry Pi backend

Before the ESP32, a Raspberry Pi ran a FastAPI server (`backend/`) with the same API on port 8765. It is
still useful as a laptop dev server with fake sensors:

```bash
cd backend
python3 -m venv venv
venv/bin/pip install fastapi "uvicorn[standard]" pydantic websockets aiosqlite httpx
venv/bin/python main.py --mock
```

On a Pi, `cd backend && bash setup.sh` installs everything (1-Wire/I2C, venv, systemd services
`sensorhub` and `sensorhub-pwa`). It is safe to re-run. Check it with
`sudo systemctl status sensorhub sensorhub-pwa` and `journalctl -u sensorhub -f`. If the Pi's
`Tumbler-Iot` hotspot doesn't come up, run `sudo systemctl restart hostapd@wlan0`.

Optional services: **Twilio** SMS for Forgot-PIN (falls back to showing a test OTP on screen) and
**Firebase** push (`FIREBASE_PROJECT_ID`, `FIREBASE_CLIENT_EMAIL`, `FIREBASE_PRIVATE_KEY` env vars, used by
`app/api/send-fcm`).
