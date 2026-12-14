# Troubleshooting guide

Find the symptom, try the fix in order. Most problems on this rig have been **wiring or connection**
problems, not code. Commands assume you're at the repo root on Linux.

**First, three quick checks**

```bash
curl http://localhost:8765/api/system/state   # tumbler answering through the bridge?
curl http://localhost:8765/api/system/info    # firmware, free heap, sensor + drive status
curl http://localhost:8770/api/vision/status       # inspection server up? (optional)
```

The bridge's terminal output is the best log. It prints every connection, reconnect and non-GET request.
For the ESP32's own log, connect USB and run `~/.platformio-venv/bin/pio device monitor` (115200 baud).

---

## App and connection

| Symptom | Likely cause | Fix |
|---|---|---|
| App shows **Disconnected / Offline** | Bridge not running, wrong Server IP, or Demo Mode on | Start the bridge and wait for `connected`. In **Connection**: Server IP `localhost`, port `8765`, Demo Mode **off**, then **Save Settings**. |
| Server IP is stuck on an old value | Saved settings live in the browser's local storage | Type the right IP and Save, or clear site data for the app. |
| Tumblers 2–5 appear / readings look fake | Demo Mode is on | Connection → turn Demo Mode off → Save. |
| Old UI after rebuilding | Service worker is serving the cached bundle | Clear site data, or DevTools → Application → Service workers → Unregister, then hard reload. |
| Forgot the PIN | | Default is `0000`. Use **Forgot PIN** (needs a recovery phone), or clear the site's local storage, which resets it to `0000`. |
| Phone APK can't reach `localhost` | `localhost` on a phone is the phone itself | On a phone use the controller's address (e.g. `10.3.141.1` on the hotspot). |

## Bridge (USB / Bluetooth)

| Symptom | Likely cause | Fix |
|---|---|---|
| `Host is down` / `not reachable … retrying` | Board off, out of range, or booting | Power-cycle the board. The bridge reconnects by itself. Stay within a few metres. |
| Bluetooth connect fails right after reflashing | Old pairing key | `bluetoothctl remove <addr>`, then `pair` and `trust` again (README step 5). |
| Pairing hangs | Board asked for a PIN/passkey | Remove and pair again from `bluetoothctl`, not the desktop settings. Don't press "Connect" in the desktop settings. |
| `controller did not answer over USB` (504) on **saving a run** | Old bridge sent big requests in one burst. The ESP32's 512-byte Bluetooth buffer dropped data. | Use the current `tools/usb_bridge.py` (sends 256-byte chunks). Restart it. |
| `controller did not answer` (502) on a very large request (>~3 KB) | Board runs low on RAM with Bluetooth on | Known limit. Normal runs are ~1 KB. Reboot the board if free heap (in `/api/system/info`) gets low. |
| `Address already in use` on port 8765 | A bridge (or the old backend) is already running | Find it with `ps -eo pid,args \| grep [u]sb_bridge.py`, then `kill <pid>`. |
| USB bridge can't find the board | Charge-only cable, or no permission | Use a data cable. Check `ls /dev/ttyUSB*`. Run `sudo usermod -aG dialout $USER`, then log out and back in. |
| Board resets when the bridge opens USB | Opening the serial port toggles the reset line | Normal. Wait a few seconds for it to boot. |

## Motor and drum

| Symptom | Likely cause | Fix |
|---|---|---|
| Start pressed, nothing turns | Motor supply off, or PWM wire not on GPIO18 | Check the 24 V supply and the driver's power LED. Check PWM → GPIO18 and GND is shared. `/api/system/info` should show `"drive":{"type":"pwmdir"...}`. |
| Turns the wrong way | Motor wires swapped | Swap M+/M- at the driver, or use the direction control. |
| Direction control does nothing | DIR wire not on GPIO25 | On the MD20A, the **MA/MB** LEDs show direction. Check DIR → GPIO25. |
| Motor keeps running when the ESP32 is erased/unflashed | PWM and DIR wires swapped, or input floating | Re-check wiring against the [components list](COMPONENTS.md#wiring). Add a pull-down on PWM so the motor stays off while the board boots. |
| Motor twitches at power-up | ESP32 pins float during boot | Pull-down resistor (10 kΩ) from PWM to GND. |
| Recipe step is counting down but the drum won't start | An emergency stop (heat/pH limit) is latched, or you stopped it by hand | Check the readings, then press **Start**. Steps never restart the drum by themselves after an emergency stop. |
| Drum stops on its own mid-step | Step timer ended (`forMs` auto-stop), or the heat/pH limit was hit | Expected. Check the step timer and **Configure** limits. |
| ESP32 resets when the motor starts | Supply sag / noise on shared ground | Use a separate supply for the motor and a good common ground. Make sure the PSU is rated for the start-up surge (≥10 A for the 24 V gearmotor). |

## Sensors

| Symptom | Likely cause | Fix |
|---|---|---|
| Temperature/pH not updating in the app | Readings are only recorded while the drum is **running** | Start the drum. Check the bridge prints `sensors: connected to DAVA-Sensors`. |
| Readings marked stale | No push for more than 5 s | Sensor board out of range or rebooting. Watch the bridge log. |
| Temperature reads -127 °C or nothing | DS18B20 not detected | Check data → GPIO4, the 4.7 kΩ pull-up to 3.3 V, and VCC at 3.3 V. |
| pH stuck / no change in a buffer solution | Probe, SMA connector or board signal | Check the pH board output → GPIO33. Try a pH 4 and a pH 7 buffer. Re-seat the SMA connector. Recalibrate (`cal7`, then `cal4` over the sensor board's serial at 115200). |
| Hall reading floats | Hall sensor not wired yet (optional) | Ignore it, or wire it to GPIO14. |

## Flashing firmware

| Symptom | Fix |
|---|---|
| `Failed to connect to ESP32` | Hold **BOOT** while it says `Connecting...`. Use a data cable. Close any serial monitor or bridge that has the port open. |
| Flashed the wrong board | Always run `~/.platformio-venv/bin/esptool read-mac` first. Tumbler is `…:26:82:10`, sensor board is `…:26:ec:ec`. Re-flash the right firmware. |
| Board boot-loops after flashing | Run `~/.platformio-venv/bin/pio run -t erase` in `firmware/`, then upload again. Check for a short after rewiring. |
| Flash nearly full | Bluetooth builds use ~94 % of flash. Don't add big libraries. |
| Need to change Wi-Fi/driver settings later | Hold **BOOT** for 3 s while powering on to reopen the setup portal (`DAVA-Tumbler-Setup`, http://192.168.4.1). |

## Inspection

| Symptom | Fix |
|---|---|
| "Inspection server offline: showing sample results" | Start `cd vision && .venv/bin/python service.py`. Set **Connection → Inspection server** to `localhost`, port `8770`. The page picks it up within 15 s. |
| `service.py` exits: model not found | Train it (`train.py`, see the [README](../README.md#inspection-defect-model)) or copy `vision/models/mvtec-leather/` from a teammate. |
| Training install fails | Use Python **3.12** (`uv venv --python 3.12 .venv`). PyTorch wheels lag behind the newest Python. |
| Too many false alarms / missed defects | Move the **Sensitivity** slider on the Inspection page, then **Use this setting**. Retrain on our own photos for real hides. |

## Hotspot (Wi-Fi mode)

| Symptom | Fix |
|---|---|
| Can't see `Tumbler-Iot` | The board may be in Bluetooth-only mode (`DEFAULT_BT_ONLY`). Wi-Fi and Bluetooth don't fit together in RAM. Reflash without it for hotspot mode. |
| Joined the hotspot, app still offline | Server IP must be `10.3.141.1`, port `8765`. |

---

Still stuck? Note what you pressed, the bridge output, and `curl localhost:8765/api/system/info`, then ask the team.
