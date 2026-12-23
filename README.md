# OrthoSense ACL (CP-MD-11)

Smart knee sleeve companion and tele-rehabilitation platform for ACL post-surgical recovery tracking, built with React, Vite, Tailwind CSS, Firebase Realtime Database, Vercel Serverless Functions, and an ESP32 dual-MPU6050 simulation/hardware stack.

Developed in the Department of Medical Electronics Engineering, Dayananda Sagar College of Engineering (DSCE), Bengaluru.

## Overview

OrthoSense ACL models the end-to-end clinical workflow from hospital sleeve purchase to home physiotherapy monitoring:

1. Hospitals and physiotherapy clinics log into an isolated, hospital-scoped portal (modeled around ABDM HFR and Karnataka KPME verification records).
2. Clinicians enroll a patient by binding a purchased Sleeve Serial ID (for example `OS-ACL-048`), a 10-digit Indian mobile number, surgical procedure details, and DPDP Act 2023 informed consent.
3. The platform generates a shareable QR code and deep link (`?role=patient&hid=...&pid=...`). Demo telemetry profiles open directly for presentations, while real enrolled profiles require Fast2SMS OTP verification (or a 4-digit clinician backup PIN).
4. Patients pair their sleeve via Wokwi Live Bridge, Built-In Virtual ESP32, Web Bluetooth (BLE), or Web Serial (USB), calibrate the 0 degree baseline, complete guided flexion-extension reps with isometric holds and audio/voice cues, and submit post-set pain and swelling logs.
5. Physiotherapists track live knee flexion, valgus alignment, extension lag, adherence trajectories, and VAS pain check-ins remotely, push updated prescriptions back to the patient UI and ESP32 UART, and export CSV or printable clinical PDF reports.

## Key Features

### Multi-Tenant Access and Patient Verification
- Entry Gateway separating Verified Hospital / Physiotherapist Login, Patient Companion Login (mobile number + OTP), and an evaluator shortcut to Hardware Pinout and the 30s Clinical Benchmark.
- Hospital-scoped Firebase Realtime Database isolation under `orthosense_v5/hospitals/<hospitalId>/` so one clinic cannot view another clinic's caseload.
- Hospital onboarding request form that logs new clinic applications under `PENDING_HFR_KPME_VERIFICATION` instead of enabling open self-activation.
- Stateless server-side Fast2SMS Quick SMS OTP delivery (`/api/send-otp`) and constant-time HMAC-SHA256 verification (`/api/verify-otp`) with a 5-minute expiry, keeping API keys out of browser bundles.
- Two-track QR behavior: demo profiles (`PT-ACL-01` to `PT-ACL-03`, `PT-CITY-01`) allow direct access without login; newly enrolled patient profiles require OTP or the clinician backup PIN.

### Patient Companion Dashboard
- Interactive anatomical SVG knee rig showing sagittal flexion-extension alongside a coronal valgus collapse indicator.
- Three rehabilitation phase presets: Phase 1 (Weeks 1-2, 60 deg target, 75 deg max, 2s hold, 10 reps), Phase 2 (Weeks 3-5, 90 deg target, 105 deg max, 3s hold, 10 reps), and Phase 3 (Weeks 6-10, 120 deg target, 135 deg max, 3s hold, 12 reps).
- Hysteresis and isometric hold state machine (`WAITING_FOR_FLEXION`, `HOLDING_TARGET`, `TARGET_REACHED`) with Web Audio piezo buzzer tones and optional Web Speech voice coaching.
- Safety alarms for over-flexion beyond the prescribed max safe cap, dynamic valgus above 10 deg, and excessive angular velocity above 65 deg/s.
- Real-time 50 Hz waveform plotter comparing Complementary (`Comp`), 1D Kalman, Raw Accelerometer, and unfiltered Gyro Drift traces with live RMSE and SNR readouts.
- Post-set VAS pain (0-10) and swelling check-in modal, compact scrollable repetition audit table, session quality strip, and CSV export.

### Physiotherapist Clinical Portal
- Active caseload bar displaying live remote telemetry badges (`LIVE REMOTE STREAM`) when a patient session is active.
- Patient enrollment modal with mobile number binding, Sleeve Serial ID, surgery details, starting rehab phase, and informed consent checkbox.
- QR code sharing modal with direct/OTP mode indicator, bound sleeve serial, copyable join link, and backup PIN display for OTP-protected profiles.
- Dynamic KPI cards for Peak Session ROM, Extension Lag Diagnostic, Valgus-Free Stability, and Standardized Filter RMSE.
- Weekly peak knee flexion trajectory bar chart, VAS pain/swelling review log, two-way prescription editor, printable hospital PDF report generator, CSV export, and patient archiving.

### ESP32 Hardware Specs and Filter Benchmark
- Animated 30-second clinical goniometer benchmark (1500 samples at 50 Hz across 5 simulated flexion-extension cycles) with selectable 60 deg, 90 deg, and 120 deg trials and CSV export.
- Side-by-side comparison of Raw Accelerometer Only, Unfiltered Gyroscope Integration, Complementary Filter (`alpha = 0.96`), and 1D Kalman Filter (`Q = 0.002`, `R = 0.18`) against a `<2.0 deg` RMSE target.
- Complete ESP32 dual-I2C pinout, bill of materials (INR 1,120 prototype cost), signal processing equations, two-way UART command format, and Wokwi F12 console bridge snippet.

## Repository Structure

```text
.
├── api/
│   ├── send-otp.js               # Vercel serverless endpoint for Fast2SMS Quick SMS OTP
│   └── verify-otp.js             # Vercel serverless HMAC-SHA256 OTP verification endpoint
├── colab/
│   └── App_v5_colab.txt          # Google Colab cell copy of src/App.jsx
├── src/
│   ├── App.jsx                   # Main V5 React application
│   ├── index.css                 # Tailwind CSS entry
│   └── main.jsx                  # React DOM entry point
├── wokwi/
│   ├── diagram.json              # Wokwi ESP32 + dual MPU6050 + SSD1306 + buzzer + RGB LED schematic
│   ├── sketch.ino                # ESP32 firmware with 50 Hz filtering and two-way UART commands
│   └── wokwi_console_bridge.js   # Browser console snippet to stream Wokwi Serial JSON to the UI
├── .env.example                  # Required Vercel environment variable names
├── .gitignore
├── index.html
├── package.json
├── postcss.config.js
├── tailwind.config.js
└── vite.config.js
```

## Tech Stack

- Frontend: React 18, Vite 5, Tailwind CSS 3, Lucide React
- Backend / Serverless: Vercel Functions (Node ESM, `node:crypto`)
- Cloud Sync: Firebase Realtime Database REST API (zero extra client SDK dependencies)
- SMS OTP: Fast2SMS Quick SMS (`route: "q"` on `/dev/bulkV2`)
- Embedded Simulation / Connectivity: Wokwi (ESP32), BroadcastChannel Virtual ESP32, Web Bluetooth API, Web Serial API (115200 baud)

## Hardware Pinout and Bill of Materials

### ESP32 Wiring

| Component | Bus / Address | ESP32 GPIO Pins | Function |
| :--- | :--- | :--- | :--- |
| MPU6050 #1 (Thigh) | I2C `0x68` (AD0 = GND) | SDA: D21, SCL: D22 | Distal femur pitch and roll |
| MPU6050 #2 (Shank) | I2C `0x69` (AD0 = 3V3) | SDA: D21, SCL: D22 | Proximal tibia pitch and roll |
| 0.96" SSD1306 OLED | I2C `0x3C` | SDA: D21, SCL: D22 | ROM, target, valgus, and rep readout |
| Piezo Buzzer | PWM Tone | D25 (+), GND | 2 kHz target cue, 2.8 kHz safety alarm |
| 0 deg Calibration Button | `INPUT_PULLUP` | D4, GND | Static baseline zero-offset lock |
| RGB Status LED | Common Cathode | R: D14, G: D27, B: D26 | Yellow = Cal, Cyan = RX, Green = Hold, Red = Alert |

### Prototype Bill of Materials

| Item | Cost (INR) |
| :--- | ---: |
| ESP32 DevKit V1 (Wi-Fi + BLE) | 380 |
| 2x MPU6050 6-Axis MEMS IMU Modules | 240 |
| 0.96" SSD1306 I2C OLED Display | 180 |
| Breathable Neoprene Sleeve and Velcro Pods | 160 |
| 3.7V 500mAh LiPo Battery and TP4056 Charger | 110 |
| Piezo Buzzer, RGB LED, Resistors, and Switch | 50 |
| Total Reusable Prototype Cost | 1,120 |

## Signal Processing Equations

- Sagittal pitch and coronal roll from accelerometer axes:
  - `theta_acc,i = atan2(a_y,i, sqrt(a_x,i^2 + a_z,i^2)) * (180 / pi)`
  - `phi_roll,i = atan2(a_x,i, sqrt(a_y,i^2 + a_z,i^2)) * (180 / pi)`
- Discrete complementary filter (`fs = 50 Hz`, `alpha = 0.96` in benchmark):
  - `theta_i(t) = alpha * (theta_i(t - dt) + omega_x,i * dt) + (1 - alpha) * theta_acc,i(t)`
- Relative knee flexion and dynamic coronal valgus:
  - `theta_knee(t) = |theta_shank(t) - theta_thigh(t)| - theta_offset`
  - `phi_valgus(t) = |phi_shank(t) - phi_thigh(t)|` (alert threshold: `> 10.0 deg`)

## Local Development

```bash
npm install
npm run dev
```

For production builds:

```bash
npm run build
npm run preview
```

Note: Vite's local dev server does not run `/api/*.js` Vercel functions by default. Use `vercel dev` to test Fast2SMS OTP locally, or use the clinician backup PIN shown in the QR modal when previewing without serverless routes.

## Deploy to Vercel

1. Push this repository to GitHub (confirm `.env` is ignored and no API keys are committed).
2. Import the repository in Vercel with Framework Preset set to Vite.
3. In Vercel Project Settings -> Environment Variables, add:
   - `FAST2SMS_API_KEY`: your Fast2SMS API key (Quick API Access enabled on your Fast2SMS account)
   - `OTP_SECRET`: any private random string used to sign OTP verification tokens
4. Deploy or redeploy after adding environment variables.
5. If connecting your own Firebase Realtime Database, update `FIREBASE_DB_URL` near the top of `src/App.jsx`.

## Demo Credentials

### Pre-Verified Hospital Logins

| Hospital ID | Facility Name | Clinician ID | PIN |
| :--- | :--- | :--- | :--- |
| `DSCE-ORTHO` | DSCE Orthopaedic & Sports Rehab Centre | `PT-DR-01` (Dr. Nanditha Krishna) | `1234` |
| `DSCE-ORTHO` | DSCE Orthopaedic & Sports Rehab Centre | `PT-DR-02` (Dr. Arjun Rao) | `2468` |
| `CITY-PHYSIO` | Bengaluru Sports & ACL Physiotherapy Clinic | `PT-CITY-01` (Dr. Vivek Menon) | `5678` |

Use the Quick Fill Demo button on the login card to populate credentials automatically.

### Direct-Access Demo Telemetry Profiles

From the Entry Gateway or via QR code (`DSCE-ORTHO`), `PT-ACL-01` (Arjun M.), `PT-ACL-02` (Priya S.), and `PT-ACL-03` (Rohan K.) open directly without OTP login for immediate demonstration.

## Connecting Wokwi and Hardware

1. Saved Wokwi project: `https://wokwi.com/projects/480504098108300289` (or upload `wokwi/diagram.json` and `wokwi/sketch.ino` into a new ESP32 Wokwi project).
2. Open the Patient UI, click **Link Wokwi.com** in the banner, and start the Wokwi simulation.
3. In the Wokwi tab, open DevTools (`F12` -> Console) and paste the contents of `wokwi/wokwi_console_bridge.js` (also copyable from the **ESP32 & Filter Specs** tab).
4. Alternatively, click **Built-In ESP32 Sim** to open a BroadcastChannel virtual ESP32 window with zero external dependencies, or connect a physical ESP32 via **Connect Hardware / Wokwi** using Web Bluetooth (Chrome/Edge over HTTPS) or Web Serial (115200 baud).

### Two-Way UART Firmware Commands

Send these newline-terminated commands over USB Serial (Web Serial) or the Wokwi Serial Monitor:

- `RX:<targetDeg>,<maxSafeDeg>,<resetDeg>,<holdSec>` (example: `RX:90,105,15,3`) updates live device thresholds and returns an `RX_UPDATED` echo acknowledgment.
- `CAL` locks the current relative sensor reading as the 0 degree baseline offset.
- `RST` resets the session state and counters.

## Security and Scope Notes

- Keep `FAST2SMS_API_KEY` and `OTP_SECRET` strictly in Vercel Environment Variables; never hardcode keys in `src/App.jsx` or commit `.env` files.
- Rotate API keys after demonstrations if shared during testing.
- This is an academic engineering simulation prototype (not a certified medical device) intended for educational evaluation and rehabilitation workflow demonstration.

## Project Team

Department of Medical Electronics Engineering, Dayananda Sagar College of Engineering (DSCE), Bengaluru

- Saanvi K (048)
- V. Vijaya Rajeshwari (059)
- Rashmi (044)
- Navyasuma (038)
- Project Guide: Dr. Nanditha Krishna
