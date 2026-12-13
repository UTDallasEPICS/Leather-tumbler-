# User guide

How to use the DAVA Leather Tumbler app day to day. To install or start it, see the
[README](../README.md#quick-start-run-everything-again). If something isn't working, see the
[troubleshooting guide](TROUBLESHOOTING.md).

---

## 1. Before you start

1. Power on the **tumbler controller** and the **sensor board**.
2. Start the bridge and the app (the [Quick start](../README.md#quick-start-run-everything-again) commands),
   or open the Android app on a phone that is on the tumbler's Wi-Fi.
3. Unlock the app with your PIN. The default is **`0000`**. Change it under **Account**.
4. Make sure **Demo Mode is off** (under **Connection**). Demo Mode fakes readings and adds pretend tumblers
   2–5, and nothing you do in it reaches the real drum.

The sidebar (or the ☰ menu on a phone) has: **Home**, **All tumblers**, **Analytics**, **Inspection**, your
tumblers, and **Configure**, **Connection**, **Account** and **Help**.

---

## 2. Home and tumblers

- **Home** lists every tumbler. A **green dot / Online** means the app can reach it. A **red dot / Offline** means
  it can't. Tap a tumbler to open its page.
- Tap the **temperature** or **pH** square on Home to see all tumblers ranked by that reading. Tumblers that
  aren't running have no live reading.
- **All tumblers** shows every tumbler side by side.

---

## 3. Running the drum

On a tumbler's page:

| Control | What it does |
|---|---|
| **Start** | Asks you to confirm the drum is **loaded and the lid is closed**, then starts the motor. |
| **Stop** | Asks you to confirm, then ramps the drum down (about 1 s). |
| **Speed** | 0–100 %. Applied straight away while the drum turns. |
| **Direction** | Forward / reverse. The drum stops before it reverses, so the gearbox isn't shocked. |

The status updates on every phone and laptop connected to the same tumbler.

**Safety**
- The app sounds an alarm when temperature passes **35 °C** or pH leaves **6–8**.
- While the app is open, it stops the tumbler automatically at the heat and pH limits set under **Configure**.
- After an emergency stop, recipe steps **won't restart the drum by themselves**. Check the hides and
  the reading, then press **Start** yourself to carry on.
- Opening the app (or a second phone) never starts the drum. It only refreshes the timer of a drum that is
  already turning. If you stopped the drum by hand mid-step, press **Start** when you're ready.
- The controller always boots with the motor **stopped**, so a power cut never restarts the drum by itself.
- When a recipe step starts the drum for a set time, the **controller** stops it on time even if the phone is
  closed or out of range.

---

## 4. Runs (one batch of hides)

A run takes one batch of hides through the recipe, step by step.

**Start a run**
1. On the tumbler's page, tap **+**.
2. Enter the **hide weight** (kg). Recipe amounts are a percentage of it (200 % water on 100 kg = 200 L), so the app shows real quantities.
3. The run opens at the first step.

**Work through the steps**
- Each step lists what to **add** (water, lime, salt…) with amounts. Tick each one as it goes in.
- Steps with a **run time** start the drum for that time and stop it when the timer ends. You can pick from the
  allowed times (e.g. 30 / 45 / 60 min) and add extra minutes.
- **Rest** steps keep the drum still for the time shown.
- **Checks** (pH, cut check, brine density) ask you to enter what you measured.
- **Tasks** (drain, flesh, split, filter the hair) are tick-boxes for the manual work.
- You can finish a step early. The app records that it was cut short.

**Recipe stages** (Original recipe): Soaking → Liming → Deliming & bating → Pickling → Tanning.

While the drum turns, the controller records **temperature and pH for each stage**, whether or not an app is open.

**One run per tumbler.** A tumbler takes a new run only after the current one is finished and the leather is
out. If a run was never logged properly or something went wrong, open it and tap **Override** (you'll be asked
for a reason). It ends as *overridden* and a new run can start.

**Status line under a run**

| Line | Meaning |
|---|---|
| Saved on the tumbler | Up to date. |
| Offline · changes will sync | Saved on this device; sent when the tumbler is reachable again. |
| Updated on another device | Someone else changed it; you're seeing their version. |
| Saved on this device only | The controller's firmware is too old for shared runs. Flash the current firmware. |

---

## 5. Analytics and suggestions

- **Analytics** shows temperature and pH over time, plus the readings table.
- Once a tumbler has **5 completed runs**, the app warns when readings drift from what's usual for it.
- From **8 runs** it points out what seems to affect pH, temperature and drum speed.
- Tap **Don't show again** to hide a suggestion until more runs are logged.

---

## 6. Inspection (leather defects)

The **Inspection** page checks photos of the leather with a defect model.

1. **Check a hide:** choose the tumbler, the run (or *Not part of a run*) and when the photo was taken (a stage,
   or *Finished leather*). Then take or upload a photo of the **grain side, flat, filling the frame, under the
   same light every time**.
2. The model gives a **score** and a **heatmap** of where it thinks the defect is. Photos at or above the
   threshold are **flagged**.
3. **Confirm what it was:** good, uneven color, cut/tear, fold/crease, stain/residue or hole/poke. Confirmed labels
   feed the defect counts and the per-run comparison.
4. **How good is the model** shows how many test defects it catches and its false alarms. The **Sensitivity**
   slider trades false alarms against missed defects. Press **Use this setting** to keep it.
5. **Defects** and **Process** panels link defects to runs and their stage temperature and pH.

If the model server isn't running, the page shows **sample results** with an *Inspection server offline*
banner. It switches to the live model by itself once the server is up.

---

## 7. Settings pages

| Page | What's there |
|---|---|
| **Configure** | Heat limit, min/max pH alarms, target number of cycles. Press **Save Configuration**. |
| **Connection** | Server IP and port of the tumbler (`localhost` / `8765` with the bridge, `10.3.141.1` on the hotspot), Inspection server, Shelly IP, Demo Mode, test notifications. Press **Save Settings**. |
| **Account** | Change PIN (old PIN, new PIN twice), recovery phone for *Forgot PIN*. |
| **Help** | Short in-app version of this guide. |

---

## 8. End of the day

1. Make sure the drum is **stopped** and the current run step is saved ("Saved on the tumbler").
2. Stop the bridge (`Ctrl+C`), the app and the inspection server.
3. Power off the motor supply first, then the ESP32 boards.

Runs, settings and cycles are kept in the controller's flash. The live reading history (last 200 readings) is
kept in RAM and is cleared when it powers off. Per-stage run totals are saved.
