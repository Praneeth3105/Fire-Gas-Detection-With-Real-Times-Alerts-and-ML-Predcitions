# FireGuard AI

IoT-Based Intelligent Fire and Gas Leakage Detection, Emergency Response and Real-Time Alert System using ESP32, GPS, Firebase, Telegram and Machine Learning.

## Overview

FireGuard monitors flame and MQ-2 gas sensor readings, activates a local buzzer, publishes sensor data to Firebase and sends Telegram alerts. A local Python dashboard provides monitoring, manual installation location settings, dataset export and Random Forest classification.

## Features

- Real-time flame and gas monitoring
- ESP32-hosted web dashboard and safe simulation controls
- Firebase Realtime Database integration with email/password authentication
- Telegram alerts for actual sensor conditions and simulated events
- Manual installation coordinates and Google Maps links
- CSV dataset export and pure-Python Random Forest training
- Python monitoring dashboard with model statistics

## Hardware

| Component | ESP32 connection |
|---|---|
| Flame sensor digital output | GPIO 27 |
| MQ-2 analog output | GPIO 34 through voltage divider |
| Relay IN (active LOW) | GPIO 26 |
| Buzzer control (active HIGH) | GPIO 33 |
| GPS TX | GPIO 14 |
| GPS RX (optional) | GPIO 12 |

Use a common ground, appropriate power supplies and a suitable driver for loads. The MQ-2 analog output must not exceed ESP32 ADC voltage limits; use a suitable voltage divider. GPIO 12 is a boot-strapping pin; leave GPS RX disconnected if not required. Manual location works without a GPS fix.

## Project structure

```text
FireGuard-AI/
├── ESP32/FireGuard/FireGuard.ino
├── Firebase/database_rules.json
├── Machine_Learning/
│   ├── dashboard.py
│   ├── export_data.py
│   ├── train_model.py
│   ├── test_telegram.py
│   ├── config.example.json
│   ├── dataset/fire_gas_dataset.csv
│   └── models/fireguard_model.json
├── .gitignore
└── README.md
```

The dataset and trained model may be generated later. Keep the sketch folder and sketch filename identical. Adjust paths if your local folder names differ.

## Installation (Windows)

Install Git, Python 3.11 and Arduino IDE 2.x. Open PowerShell:

```powershell
git clone https://github.com/YOUR_USERNAME/FireGuard-AI.git
cd FireGuard-AI\Machine_Learning
py -3.11 -m venv venv
.\venv\Scripts\python.exe --version
Copy-Item config.example.json config.json
```

Replace YOUR_USERNAME with the actual repository owner. No pip installation is required for the standard-library Python implementation. Using the virtual environment interpreter directly avoids PowerShell activation-policy issues.

## Firebase setup

1. Create a Firebase project and Realtime Database.
2. Enable Email/Password authentication and create a dedicated device user.
3. Copy the Web API key, database URL, user email and password into the local config.json and local Arduino credentials.
4. Configure database rules for the authorized device UID. Do not enable public read/write access.

Database paths:

```text
fire_gas_system/
├── current
├── history
├── alerts
└── location_settings
```

Example location_settings:

```json
{"mode":"manual","name":"Your installation","latitude":16.0,"longitude":80.0}
```

These are example coordinates only. Enter and verify your actual installation location in the dashboard.

## Telegram setup

Create a bot using @BotFather, start a chat with the bot and obtain your chat ID. Enter the bot token and chat ID in local configuration and the local ESP32 sketch. Test:

```powershell
.\venv\Scripts\python.exe test_telegram.py
```

## Arduino setup

1. Install the esp32 board package by Espressif Systems using Boards Manager.
2. Install TinyGPSPlus and ArduinoJson (version 7) using Library Manager.
3. Open FireGuard.ino and configure local Wi-Fi, Firebase and Telegram credentials. Keep the trusted CA certificates in the sketch.
4. Select ESP32 Dev Module and the correct COM port.
5. Verify, upload and open Serial Monitor at 115200 baud.
6. Open the ESP32 IP address printed in Serial Monitor.

Use the Test Fire, Test Gas and Test Fire + Gas buttons to verify the demonstration workflow. Test mode expires after 30 seconds. Real sensor alarms remain active during testing.

## Python dashboard

From Machine_Learning:

```powershell
.\venv\Scripts\python.exe -m py_compile dashboard.py
.\venv\Scripts\python.exe dashboard.py
```

Open http://127.0.0.1:8081 in a browser. Use Ctrl+C to stop the server.

Enter the installation name, latitude and longitude in Manual GPS Location Settings. Click Save Location to Firebase, then Load Saved Location. The saved location remains visible even if hardware GPS is waiting for a satellite fix. The updated ESP32 firmware can retrieve the saved location for Telegram alerts without the Python dashboard running, provided network and Firebase access are available.

## Dataset and ML

Use Export Firebase Data and Train Model in the dashboard, or run:

```powershell
.\venv\Scripts\python.exe export_data.py
.\venv\Scripts\python.exe train_model.py
```

Classes: NORMAL, FIRE, GAS, FIRE_AND_GAS. Live readings are used for export; demonstration readings are excluded. Threshold-derived labels are demonstration labels, not independently verified ground truth. A single-class dataset cannot validate multiclass detection. Tree agreement is not measured accuracy. Do not create hazardous conditions to collect training data.

## Troubleshooting

| Issue | Check |
|---|---|
| Python command unavailable | Install Python 3.11 and check py -3.11 --version |
| Missing configuration | Copy config.example.json to config.json and fill in credentials |
| Firebase 401/403 | Authentication, UID rules and configuration |
| Port 8081 already in use | Stop the previous dashboard instance |
| GPS waiting for fix | Use saved manual installation coordinates |
| Telegram alert missing | Check bot token, chat ID, network, TLS/NTP and Serial Monitor |
| Insufficient class data | Collect safe, appropriately labelled data; do not fabricate accuracy |

## Safety and security

This is an educational prototype, not a certified fire or gas alarm. Do not rely on it for life safety. Never operate an ordinary relay or fan in a potentially flammable atmosphere. Use software simulation in clean air. Do not expose real passwords, bot tokens or private datasets in GitHub. Replace hardcoded secrets in the tracked Arduino sketch with placeholders before committing, and rotate any previously exposed credentials. Keep TLS verification enabled.
