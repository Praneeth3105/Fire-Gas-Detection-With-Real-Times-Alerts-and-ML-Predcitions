#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>

#include <WebServer.h>
#include <TinyGPS++.h>
#include <ArduinoJson.h>

// ==========================================
// WIFI CONFIGURATION
// ==========================================

const char* WIFI_NAME = "OnePlus Nord CE 2 Lite 5G";
const char* WIFI_PASSWORD = "AKTM@2231";

// ==========================================
// PIN CONFIGURATION
// ==========================================

#define FLAME 27
#define GAS 34
#define FAN 26
#define BUZZER 33

#define GPS_RX 14
#define GPS_TX 12

#define GAS_THRESHOLD 1800

#define RELAY_ON LOW
#define RELAY_OFF HIGH

// ==========================================
// GLOBAL VARIABLES
// ==========================================

WebServer server(80);
TinyGPSPlus gps;
HardwareSerial gpsSerial(2);

bool flameDetected = false;
bool gasDetected = false;
bool alarmActive = false;
bool fanActive = false;
bool realAlarm = false;

int gasValue = 0;
int demoMode = 0;

unsigned long lastRead = 0;
unsigned long lastWiFiCheck = 0;
unsigned long demoStarted = 0;
unsigned long lastGPSByte = 0;

bool gpsDataReceived = false;

String lastIP = "";
String systemStatus = "INITIALIZING";

// ==========================================
// EMBEDDED HTML, CSS AND JAVASCRIPT
// ==========================================

const char PAGE[] PROGMEM = R"HTML(

<!DOCTYPE html>
<html lang="en">

<head>

<meta charset="UTF-8">

<meta name="viewport"
content="width=device-width, initial-scale=1.0">

<title>FireGuard Monitoring System</title>

<style>

* {
    box-sizing: border-box;
}

body {
    margin: 0;
    font-family: Arial, sans-serif;
    background: #0b1120;
    color: #f8fafc;
}

header {
    background: #111827;
    padding: 25px;
    border-bottom: 1px solid #334155;
}

header h1 {
    color: #fb923c;
    margin: 0;
    font-size: 32px;
}

header p {
    color: #94a3b8;
    margin-bottom: 0;
    line-height: 1.6;
}

.container {
    max-width: 1200px;
    margin: auto;
    padding: 25px;
}

.status-banner {
    background: #14532d;
    border: 1px solid #22c55e;
    border-radius: 15px;
    padding: 25px;
    margin-bottom: 25px;
}

.status-banner h2 {
    margin: 0 0 10px;
}

.status-banner p {
    margin: 0;
}

.grid {
    display: grid;
    grid-template-columns:
        repeat(auto-fit, minmax(230px, 1fr));
    gap: 20px;
}

.card {
    background: #172033;
    border: 1px solid #334155;
    padding: 25px;
    border-radius: 15px;
}

.card h3 {
    color: #94a3b8;
    font-size: 15px;
    margin-top: 0;
}

.value {
    font-size: 28px;
    font-weight: bold;
    margin: 15px 0;
}

.green {
    color: #4ade80;
}

.red {
    color: #f87171;
}

.orange {
    color: #fb923c;
}

.blue {
    color: #38bdf8;
}

.progress {
    background: #334155;
    height: 12px;
    border-radius: 20px;
    overflow: hidden;
}

.progress-fill {
    background: #22c55e;
    width: 0%;
    height: 100%;
    transition: width 0.4s;
}

.section {
    margin-top: 25px;
}

.info-row {
    display: flex;
    justify-content: space-between;
    gap: 15px;
    padding: 15px 0;
    border-bottom: 1px solid #334155;
}

.info-row span:last-child {
    text-align: right;
}

button, .map-button {
    background: #2563eb;
    color: white;
    border: none;
    border-radius: 8px;
    padding: 13px 20px;
    cursor: pointer;
    text-decoration: none;
    font-size: 14px;
    display: inline-block;
    margin: 5px;
}

button:hover {
    opacity: 0.85;
}

.test-fire {
    background: #dc2626;
}

.test-gas {
    background: #ea580c;
}

.test-both {
    background: #9333ea;
}

.normal {
    background: #15803d;
}

.warning {
    background: #422006;
    color: #fde68a;
    border: 1px solid #a16207;
    padding: 15px;
    border-radius: 10px;
    line-height: 1.6;
}

footer {
    text-align: center;
    color: #94a3b8;
    padding: 30px;
    font-size: 13px;
}

@media(max-width: 600px) {
    .container {
        padding: 15px;
    }

    header h1 {
        font-size: 26px;
    }

    .grid {
        grid-template-columns: 1fr;
    }
}

</style>

</head>

<body>

<header>

<h1>FireGuard</h1>

<p>
IoT-Based Intelligent Fire and Gas Leakage
Detection and Emergency Alert System
</p>

</header>

<div class="container">

<div class="status-banner" id="banner">

<h2 id="systemStatus">CONNECTING...</h2>

<p id="systemMessage">
Waiting for ESP32 sensor data
</p>

</div>

<div class="grid">

<div class="card">

<h3>FLAME SENSOR</h3>

<div class="value green" id="flame">
--
</div>

<p>Infrared flame detection</p>

</div>

<div class="card">

<h3>MQ-2 GAS SENSOR</h3>

<div class="value blue" id="gas">
-- ADC
</div>

<div class="progress">

<div class="progress-fill" id="gasBar">
</div>

</div>

<p id="gasStatus">Waiting...</p>

</div>

<div class="card">

<h3>EXHAUST FAN - K1</h3>

<div class="value" id="fan">
--
</div>

<p>12V DC fan relay command</p>

</div>

<div class="card">

<h3>EMERGENCY BUZZER</h3>

<div class="value" id="buzzer">
--
</div>

<p>Automatic emergency alert</p>

</div>

</div>

<div class="card section">

<h2>GPS Location Tracking</h2>

<div class="info-row">
<span>GPS Status</span>
<span id="gpsStatus">Waiting...</span>
</div>

<div class="info-row">
<span>Satellites</span>
<span id="satellites">0</span>
</div>

<div class="info-row">
<span>Latitude</span>
<span id="latitude">--</span>
</div>

<div class="info-row">
<span>Longitude</span>
<span id="longitude">--</span>
</div>

<div class="info-row">
<span>GPS Characters Received</span>
<span id="gpsChars">0</span>
</div>

<br>

<a id="mapLink"
class="map-button"
target="_blank"
rel="noopener noreferrer"
style="display:none">

Open Location in Google Maps

</a>

</div>

<div class="card section">

<h2>Device Information</h2>

<div class="info-row">
<span>Device</span>
<span>ESP32</span>
</div>

<div class="info-row">
<span>Wi-Fi Connection</span>
<span id="wifiStatus">--</span>
</div>

<div class="info-row">
<span>IP Address</span>
<span id="ipAddress">--</span>
</div>

<div class="info-row">
<span>Signal Strength</span>
<span id="rssi">--</span>
</div>

<div class="info-row">
<span>Operating Mode</span>
<span id="mode">--</span>
</div>

<div class="info-row">
<span>Gas Threshold</span>
<span id="threshold">1800 ADC</span>
</div>

<div class="info-row">
<span>Real Flame Reading</span>
<span id="realFlame">--</span>
</div>

<div class="info-row">
<span>Real Gas Reading</span>
<span id="realGas">--</span>
</div>

<div class="info-row">
<span>Last Updated</span>
<span id="updated">--</span>
</div>

</div>

<div class="card section">

<h2>Project Demonstration</h2>

<p>
Test the emergency response without releasing
gas or creating a real fire.
</p>

<button class="normal"
onclick="setDemo(0)">
Live / Normal
</button>

<button class="test-fire"
onclick="setDemo(1)">
Test Fire
</button>

<button class="test-gas"
onclick="setDemo(2)">
Test Gas
</button>

<button class="test-both"
onclick="setDemo(3)">
Test Fire + Gas
</button>

<p class="warning">

Demonstration mode expires after 30 seconds.
The ordinary fan operates only during clean-air
demonstrations. Actual sensor alarms remain active
during testing.

</p>

</div>

</div>

<footer>

FireGuard | ESP32 IoT Monitoring System
<br><br>
Sensor-Based Detection | GPS | Emergency Alert

</footer>

<script>

function updateValue(id, value, color) {

    const element = document.getElementById(id);

    element.textContent = value;

    element.className = "value " + color;
}

async function updateDashboard() {

    try {

        const response = await fetch(
            "/data",
            {cache: "no-store"}
        );

        if (!response.ok) {
            throw new Error("Connection failed");
        }

        const d = await response.json();

        document.getElementById(
            "systemStatus"
        ).textContent = d.status;

        const banner =
            document.getElementById("banner");

        if (d.alarm) {

            banner.style.background = "#7f1d1d";
            banner.style.borderColor = "#ef4444";

            document.getElementById(
                "systemMessage"
            ).textContent =
                "Emergency condition detected";

        } else {

            banner.style.background = "#14532d";
            banner.style.borderColor = "#22c55e";

            document.getElementById(
                "systemMessage"
            ).textContent =
                "No active alarm - monitoring";

        }

        updateValue(
            "flame",
            d.flame ? "DETECTED" : "CLEAR",
            d.flame ? "red" : "green"
        );

        updateValue(
            "gas",
            d.gas + " ADC",
            d.gasDetected ? "red" : "blue"
        );

        updateValue(
            "fan",
            d.fan ? "ON" : "OFF",
            d.fan ? "orange" : "green"
        );

        updateValue(
            "buzzer",
            d.alarm ? "ON" : "OFF",
            d.alarm ? "red" : "green"
        );

        document.getElementById(
            "gasStatus"
        ).textContent =
            d.gasDetected
            ? "Gas threshold exceeded"
            : "Below gas threshold";

        const gasBar =
            document.getElementById("gasBar");

        gasBar.style.width =
            Math.min(100, d.gas / 4095 * 100)
            + "%";

        gasBar.style.background =
            d.gasDetected ? "#ef4444" : "#22c55e";

        document.getElementById(
            "gpsStatus"
        ).textContent = d.gpsStatus;

        document.getElementById(
            "satellites"
        ).textContent = d.satellites;

        document.getElementById(
            "gpsChars"
        ).textContent = d.gpsChars;

        document.getElementById(
            "latitude"
        ).textContent =
            d.gpsValid ? d.latitude.toFixed(6) : "--";

        document.getElementById(
            "longitude"
        ).textContent =
            d.gpsValid ? d.longitude.toFixed(6) : "--";

        const map =
            document.getElementById("mapLink");

        if (d.gpsValid) {

            map.style.display = "inline-block";

            map.href =
                "https://maps.google.com/?q=" +
                d.latitude + "," + d.longitude;

        } else {

            map.style.display = "none";

        }

        document.getElementById(
            "wifiStatus"
        ).textContent = "CONNECTED";

        document.getElementById(
            "ipAddress"
        ).textContent = d.ip;

        document.getElementById(
            "rssi"
        ).textContent = d.rssi + " dBm";

        document.getElementById(
            "mode"
        ).textContent = d.mode + " / " + d.source;

        document.getElementById(
            "threshold"
        ).textContent = d.threshold + " ADC";

        document.getElementById(
            "realFlame"
        ).textContent =
            d.realFlame ? "DETECTED" : "CLEAR";

        document.getElementById(
            "realGas"
        ).textContent = d.realGas + " ADC";

        document.getElementById(
            "updated"
        ).textContent =
            new Date().toLocaleTimeString();

    } catch (error) {

        document.getElementById(
            "systemStatus"
        ).textContent = "DEVICE OFFLINE";

        document.getElementById(
            "systemMessage"
        ).textContent =
            "Connection lost. Readings may be outdated.";

        document.getElementById(
            "wifiStatus"
        ).textContent = "DISCONNECTED";

        document.getElementById(
            "banner"
        ).style.background = "#334155";

    }

}

async function setDemo(mode) {

    try {

        const response = await fetch(
            "/demo?mode=" + mode,
            {method: "POST"}
        );

        if (!response.ok) {
            throw new Error("Request failed");
        }

        updateDashboard();

    } catch (error) {

        alert("ESP32 connection failed");

    }

}

async function refreshLoop() {

    await updateDashboard();

    setTimeout(refreshLoop, 1000);

}

refreshLoop();

</script>

</body>

</html>

)HTML";

// ==========================================
// REAL SENSOR VARIABLES
// ==========================================

bool realFlame = false;
int realGas = 0;

// ==========================================
// GPS STATUS
// ==========================================

bool gpsConnected() {

    return gpsDataReceived &&
           millis() - lastGPSByte < 5000;
}

bool gpsValid() {

    return gpsConnected() &&
           gps.location.isValid() &&
           gps.location.age() < 10000;
}

String getGPSStatus() {

    if (!gpsConnected()) {

        return "NO GPS SERIAL DATA";

    }

    if (!gpsValid()) {

        return "WAITING FOR SATELLITE FIX";

    }

    return "LOCATION FIXED";
}

// ==========================================
// READ SENSORS AND CONTROL OUTPUTS
// ==========================================

void readSensors() {

    realFlame = digitalRead(FLAME) == LOW;

    realGas = analogRead(GAS);

    bool realGasDetected =
        realGas >= GAS_THRESHOLD;

    realAlarm =
        realFlame || realGasDetected;

    // Automatically return to live mode
    // after 30 seconds.

    if (demoMode != 0 &&
        millis() - demoStarted >= 30000) {

        demoMode = 0;

    }

    flameDetected =
        realFlame ||
        demoMode == 1 ||
        demoMode == 3;

    gasDetected =
        realGasDetected ||
        demoMode == 2 ||
        demoMode == 3;

    gasValue = realGas;

    if (demoMode == 2 || demoMode == 3) {

        gasValue = max(realGas, 2600);

    }

    // Emergency buzzer condition

    alarmActive =
        flameDetected || gasDetected;

    // Ordinary fan is restricted to
    // clean-air demonstration mode.

    fanActive =
        demoMode != 0 &&
        !realAlarm &&
        realGas > 0;

    // Relay K1 - active LOW

    digitalWrite(
        FAN,
        fanActive ? RELAY_ON : RELAY_OFF
    );

    // Buzzer - active HIGH

    digitalWrite(
        BUZZER,
        alarmActive ? HIGH : LOW
    );

    // System status

    if (flameDetected && gasDetected) {

        systemStatus = "FIRE AND GAS DETECTED";

    } else if (flameDetected) {

        systemStatus = "FIRE DETECTED";

    } else if (gasDetected) {

        systemStatus = "GAS DETECTED";

    } else {

        systemStatus = "SYSTEM NORMAL";

    }
}

// ==========================================
// SEND LIVE JSON DATA TO WEBPAGE
// ==========================================

const char* API_KEY = "AIzaSyBmvXreMoshuntu1R8rbTTEMZvFR6yGDjY";
const char* DB = "https://nd-project-1d7d7-default-rtdb.firebaseio.com";
const char* EMAIL = "muvvalapraneeth@gmail.com";
const char* PASSWORD = "AKTM@2231";
const char* BOT = "9187398551:AAEnEVqsT8ZSQGUgsdNhbD-UmRmaCEBkXzM";
const char* CHAT = "5894540112";

static const char ROOTS[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo
27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w
Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw
TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl
qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH
szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8
Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk
MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92
wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p
aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN
VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb
C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe
QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy
h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4
7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J
ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef
MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/
Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT
6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ
0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm
2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb
bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlrsWNBCUaqxElqjANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjIwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjIwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQDO3v2m++zsFDQ8BwZabFn3GTXd98GdVarTzTukk3LvCvpt
nfbwhYBboUhSnznFt+4orO/LdmgUud+tAWyZH8QiHZ/+cnfgLFuv5AS/T3KgGjSY
6Dlo7JUle3ah5mm5hRm9iYz+re026nO8/4Piy33B0s5Ks40FnotJk9/BW9BuXvAu
MC6C/Pq8tBcKSOWIm8Wba96wyrQD8Nr0kLhlZPdcTK3ofmZemde4wj7I0BOdre7k
RXuJVfeKH2JShBKzwkCX44ofR5GmdFrS+LFjKBC4swm4VndAoiaYecb+3yXuPuWg
f9RhD1FLPD+M2uFwdNjCaKH5wQzpoeJ/u1U8dgbuak7MkogwTZq9TwtImoS1mKPV
+3PBV2HdKFZ1E66HjucMUQkQdYhMvI35ezzUIkgfKtzra7tEscszcTJGr61K8Yzo
dDqs5xoic4DSMPclQsciOzsSrZYuxsN2B6ogtzVJV+mSSeh2FnIxZyuWfoqjx5RW
Ir9qS34BIbIjMt/kmkRtWVtd9QCgHJvGeJeNkP+byKq0rxFROV7Z+2et1VsRnTKa
G73VululycslaVNVJ1zgyjbLiGH7HrfQy+4W+9OmTN6SpdTi3/UGVN4unUu0kzCq
gc7dGtxRcw1PcOnlthYhGXmy5okLdWTK1au8CcEYof/UVKGFPP0UJAOyh9OktwID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQUu//KjiOfT5nK2+JopqUVJxce2Q4wDQYJKoZIhvcNAQEMBQADggIBAB/Kzt3H
vqGf2SdMC9wXmBFqiN495nFWcrKeGk6c1SuYJF2ba3uwM4IJvd8lRuqYnrYb/oM8
0mJhwQTtzuDFycgTE1XnqGOtjHsB/ncw4c5omwX4Eu55MaBBRTUoCnGkJE+M3DyC
B19m3H0Q/gxhswWV7uGugQ+o+MePTagjAiZrHYNSVc61LwDKgEDg4XSsYPWHgJ2u
NmSRXbBoGOqKYcl3qJfEycel/FVL8/B/uWU9J2jQzGv6U53hkRrJXRqWbTKH7QMg
yALOWr7Z6v2yTcQvG99fevX4i8buMTolUVVnjWQye+mew4K6Ki3pHrTgSAai/Gev
HyICc/sgCq+dVEuhzf9gR7A/Xe8bVr2XIZYtCtFenTgCR2y59PYjJbigapordwj6
xLEokCZYCDzifqrXPW+6MYgKBesntaFJ7qBFVHvmJ2WZICGoo7z7GJa7Um8M7YNR
TOlZ4iBgxcJlkoKM8xAfDoqXvneCbT+PHV28SSe9zE8P4c52hgQjxcCMElv924Sg
JPFI/2R80L5cFtHvma3AH/vLrrw4IgYmZNralw4/KBVEqE8AyvCazM90arQ+POuV
7LXTWtiBmelDGDfrs7vRWGJB82bSj6p4lVQgw1oudCvV0b4YacCs1aTPObpRhANl
6WLAYv7YTVWW4tAR+kg0Eeye7QUd5MjWHYbL
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPluILrIPglJ209ZjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjMwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjMwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AAQfTzOHMymKoYTey8chWEGJ6ladK0uFxh1MJ7x/JlFyb+Kf1qPKzEUURout736G
jOyxfi//qXGdGIRFBEFVbivqJn+7kAHjSxm65FSWRQmx1WyRRK2EE46ajA2ADDL2
4CejQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBTB8Sa6oC2uhYHP0/EqEr24Cmf9vDAKBggqhkjOPQQDAwNpADBmAjEA9uEglRR7
VKOQFhG/hMjqb2sXnh5GmCCbn9MN2azTL818+FsuVbu/3ZL3pAzcMeGiAjEA/Jdm
ZuVDFhOD3cffL74UOO0BzrEXGhF16b0DjyZ+hOXJYKaV11RZt+cRLInUue4X
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi
QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR
HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D
9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8
p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDdTCCAl2gAwIBAgILBAAAAAABFUtaw5QwDQYJKoZIhvcNAQEFBQAwVzELMAkG
A1UEBhMCQkUxGTAXBgNVBAoTEEdsb2JhbFNpZ24gbnYtc2ExEDAOBgNVBAsTB1Jv
b3QgQ0ExGzAZBgNVBAMTEkdsb2JhbFNpZ24gUm9vdCBDQTAeFw05ODA5MDExMjAw
MDBaFw0yODAxMjgxMjAwMDBaMFcxCzAJBgNVBAYTAkJFMRkwFwYDVQQKExBHbG9i
YWxTaWduIG52LXNhMRAwDgYDVQQLEwdSb290IENBMRswGQYDVQQDExJHbG9iYWxT
aWduIFJvb3QgQ0EwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDaDuaZ
jc6j40+Kfvvxi4Mla+pIH/EqsLmVEQS98GPR4mdmzxzdzxtIK+6NiY6arymAZavp
xy0Sy6scTHAHoT0KMM0VjU/43dSMUBUc71DuxC73/OlS8pF94G3VNTCOXkNz8kHp
1Wrjsok6Vjk4bwY8iGlbKk3Fp1S4bInMm/k8yuX9ifUSPJJ4ltbcdG6TRGHRjcdG
snUOhugZitVtbNV4FpWi6cgKOOvyJBNPc1STE4U6G7weNLWLBYy5d4ux2x8gkasJ
U26Qzns3dLlwR5EiUWMWea6xrkEmCMgZK9FGqkjWZCrXgzT/LCrBbBlDSgeF59N8
9iFo7+ryUp9/k5DPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNVHRMBAf8E
BTADAQH/MB0GA1UdDgQWBBRge2YaRQ2XyolQL30EzTSo//z9SzANBgkqhkiG9w0B
AQUFAAOCAQEA1nPnfE920I2/7LqivjTFKDK1fPxsnCwrvQmeU79rXqoRSLblCKOz
yj1hTdNGCbM+w6DjY1Ub8rrvrTnhQ7k4o+YviiY776BQVvnGCv04zcQLcFGUl5gE
38NflNUVyRRBnMRddWQVDf9VMOyGj/8N7yy5Y0b2qvzfvGn9LhJIZJrglfCm7ymP
AbEVtQwdpf5pLGkkeB6zpxxxYu7KyJesF12KwvhHhm4qxFYxldBniYUr+WymXUad
DKqC5JlR3XC321Y9YeRq4VzW9v493kHMB65jUr9TU/Qr6cf9tveCX4XSQRjbgbME
HMUfpIBvFSDJ3gyICh3WZlXi/EjJKSZp4A==
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIF3jCCA8agAwIBAgIQAf1tMPyjylGoG7xkDjUDLTANBgkqhkiG9w0BAQwFADCB
iDELMAkGA1UEBhMCVVMxEzARBgNVBAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0pl
cnNleSBDaXR5MR4wHAYDVQQKExVUaGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNV
BAMTJVVTRVJUcnVzdCBSU0EgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMTAw
MjAxMDAwMDAwWhcNMzgwMTE4MjM1OTU5WjCBiDELMAkGA1UEBhMCVVMxEzARBgNV
BAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNleSBDaXR5MR4wHAYDVQQKExVU
aGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMTJVVTRVJUcnVzdCBSU0EgQ2Vy
dGlmaWNhdGlvbiBBdXRob3JpdHkwggIiMA0GCSqGSIb3DQEBAQUAA4ICDwAwggIK
AoICAQCAEmUXNg7D2wiz0KxXDXbtzSfTTK1Qg2HiqiBNCS1kCdzOiZ/MPans9s/B
3PHTsdZ7NygRK0faOca8Ohm0X6a9fZ2jY0K2dvKpOyuR+OJv0OwWIJAJPuLodMkY
tJHUYmTbf6MG8YgYapAiPLz+E/CHFHv25B+O1ORRxhFnRghRy4YUVD+8M/5+bJz/
Fp0YvVGONaanZshyZ9shZrHUm3gDwFA66Mzw3LyeTP6vBZY1H1dat//O+T23LLb2
VN3I5xI6Ta5MirdcmrS3ID3KfyI0rn47aGYBROcBTkZTmzNg95S+UzeQc0PzMsNT
79uq/nROacdrjGCT3sTHDN/hMq7MkztReJVni+49Vv4M0GkPGw/zJSZrM233bkf6
c0Plfg6lZrEpfDKEY1WJxA3Bk1QwGROs0303p+tdOmw1XNtB1xLaqUkL39iAigmT
Yo61Zs8liM2EuLE/pDkP2QKe6xJMlXzzawWpXhaDzLhn4ugTncxbgtNMs+1b/97l
c6wjOy0AvzVVdAlJ2ElYGn+SNuZRkg7zJn0cTRe8yexDJtC/QV9AqURE9JnnV4ee
UB9XVKg+/XRjL7FQZQnmWEIuQxpMtPAlR1n6BB6T1CZGSlCBst6+eLf8ZxXhyVeE
Hg9j1uliutZfVS7qXMYoCAQlObgOK6nyTJccBz8NUvXt7y+CDwIDAQABo0IwQDAd
BgNVHQ4EFgQUU3m/WqorSs9UgOHYm8Cd8rIDZsswDgYDVR0PAQH/BAQDAgEGMA8G
A1UdEwEB/wQFMAMBAf8wDQYJKoZIhvcNAQEMBQADggIBAFzUfA3P9wF9QZllDHPF
Up/L+M+ZBn8b2kMVn54CVVeWFPFSPCeHlCjtHzoBN6J2/FNQwISbxmtOuowhT6KO
VWKR82kV2LyI48SqC/3vqOlLVSoGIG1VeCkZ7l8wXEskEVX/JJpuXior7gtNn3/3
ATiUFJVDBwn7YKnuHKsSjKCaXqeYalltiz8I+8jRRa8YFWSQEg9zKC7F4iRO/Fjs
8PRF/iKz6y+O0tlFYQXBl2+odnKPi4w2r78NBc5xjeambx9spnFixdjQg3IM8WcR
iQycE0xyNN+81XHfqnHd4blsjDwSXWXavVcStkNr/+XeTWYRUc+ZruwXtuhxkYze
Sf7dNXGiFSeUHM9h4ya7b6NnJSFd5t0dCy5oGzuCr+yDZ4XUmFF0sbmZgIn/f3gZ
XHlKYC6SQK5MNyosycdiyA5d9zZbyuAlJQG03RoHnHcAP9Dc1ew91Pq7P8yF1m9/
qS3fuQL39ZeatTXaw2ewh0qpKJ4jjv9cJ2vhsE/zB+4ALtRZh8tSQZXq9EfX7mRB
VXyNWQKV3WKdwrnuWih0hKWbt5DHDAff9Yk2dDLWKMGwsAvgnEzDHNb842m1R0aB
L6KCq9NjRHDEjf8tM7qtj3u1cIiuPhnPQCjY/MiQu12ZIvVS5ljFH4gxQ+6IHdfG
jjxDah2nGN59PRbxYvnKkKj9
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
)PEM";

// Paste trusted CA PEM certificates for Google/Firebase and Telegram here.
// #include "roots.h"
struct CloudSnapshot { char data[2048]; bool gas; bool live; };
QueueHandle_t cloudQueue;
SemaphoreHandle_t cloudMutex;
String cloudData;
unsigned long cloudReceived = 0;
String token;
unsigned long tokenAt = 0;
int https(const String& url, const String& method, const String& body, String& out) {
  WiFiClientSecure client; client.setCACert(ROOTS);
  HTTPClient h; h.setConnectTimeout(10000); h.setTimeout(10000);
  if (!h.begin(client,url)) return -1;
  h.addHeader("Content-Type","application/json");
  int code = method == "GET" ? h.GET() : method == "PUT" ? h.PUT(body) : h.POST(body);
  out=h.getString();
  const char* service = url.indexOf("identitytoolkit")>=0 ? "AUTH" : url.indexOf("api.telegram.org")>=0 ? "TELEGRAM" : url.indexOf("history.json")>=0 ? "HISTORY" : "DATABASE";
  Serial.printf("[%s] %s HTTP %d\n",service,method.c_str(),code);
  if(code<0) Serial.println(HTTPClient::errorToString(code));
  h.end(); return code;
}
bool loginCloud() {
  JsonDocument d,r; d["email"]=EMAIL; d["password"]=PASSWORD; d["returnSecureToken"]=true;
  String b,o; serializeJson(d,b);
  if(https(String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=")+API_KEY,"POST",b,o)!=200 || deserializeJson(r,o)) return false;
  token=r["idToken"].as<String>(); tokenAt=millis(); return token.length()>0;
}
void cloudTask(void*) {
  CloudSnapshot snap; unsigned long historyAt=0; String lastAlert; bool logged=false;
  for(;;) {
    if(WiFi.status()!=WL_CONNECTED) Serial.println("[CLOUD] Waiting WiFi");
    else if(time(nullptr)<=1700000000) Serial.println("[CLOUD] Waiting NTP");
    if(WiFi.status()==WL_CONNECTED && time(nullptr)>1700000000 && xQueuePeek(cloudQueue,&snap,0)==pdTRUE) {
      if(!snap.gas) {logged=false;}
      JsonDocument d; if(!deserializeJson(d,snap.data)) {
        d["updated_at"][".sv"]="timestamp"; String body,out; serializeJson(d,body);
        if(token.isEmpty() || millis()-tokenAt>2700000UL) {token=""; loginCloud();}
        if(!token.isEmpty()) {
          String base=String(DB)+"/fire_gas_system/", auth=".json?auth="+token;
          int code=https(base+"current"+auth,"PUT",body,out);
          if(code==401 || code==403) token="";
          if(code==200 && https(base+"current"+auth,"GET","",out)==200) {
            xSemaphoreTake(cloudMutex,portMAX_DELAY); cloudData=out; cloudReceived=millis(); xSemaphoreGive(cloudMutex);
          }
          if(snap.live && millis()-historyAt>=10000 && https(base+"history"+auth,"POST",body,out)==200) historyAt=millis();
          if(snap.gas && !logged && https(base+"alerts"+auth,"POST",body,out)==200) logged=true;
        }
        bool actualFire=d["realFlame"].as<bool>();
        bool actualGas=d["realGas"].as<int>()>=GAS_THRESHOLD;
        bool simulation=!actualFire && !actualGas && d["mode"].as<String>()=="DEMONSTRATION";
        bool fire=actualFire || (simulation && d["flame"].as<bool>());
        bool gas=actualGas || (simulation && d["gasDetected"].as<bool>());
        String kind=fire && gas ? "FIRE AND GAS" : fire ? "FIRE" : gas ? "GAS" : "";
        String key=kind.isEmpty() ? String("") : String(simulation ? "TEST_" : "REAL_")+kind;
        if(key.isEmpty()) lastAlert="";
        if(!key.isEmpty() && key!=lastAlert && String(BOT)!="YOUR_BOT" && String(CHAT)!="YOUR_CHAT") {
          JsonDocument msg; msg["chat_id"]=CHAT;
          String text="FIREGUARD ALERT SYSTEM\n";
          text += simulation ? "Mode: SIMULATION / TEST\nNot a real emergency.\n" : "Mode: ACTUAL SENSOR ALERT\n";
          text += "Detection: "+kind+"\nReal gas ADC: "+String(d["realGas"].as<int>());
          text += "\nBuzzer: "; text += d["alarm"].as<bool>() ? "ON" : "OFF";
          text += "\nFan: "; text += d["fan"].as<bool>() ? "ON" : "OFF";
         // MANUAL LOCATION FROM FIREBASE

JsonDocument loc;
String locResponse;
bool manualValid = false;

if (!token.isEmpty()) {

    String locURL =
        String(DB) +
        "/fire_gas_system/location_settings.json?auth=" +
        token;

    int locCode = https(
        locURL,
        "GET",
        "",
        locResponse
    );

    if (locCode == 200 &&
        !deserializeJson(loc, locResponse)) {

        manualValid =
            loc["latitude"].is<double>() &&
            loc["longitude"].is<double>();

        if (manualValid) {

            double lat = loc["latitude"].as<double>();
            double lon = loc["longitude"].as<double>();

            manualValid =
                lat >= -90 && lat <= 90 &&
                lon >= -180 && lon <= 180;
        }
    }
}

if (manualValid) {

    double lat = loc["latitude"].as<double>();
    double lon = loc["longitude"].as<double>();

    String locationName =
        loc["name"] | "Installation";

    text += "\nLocation source: Manual installation";
    text += "\nLocation: " + locationName;

    text += "\nLatitude: " + String(lat, 6);
    text += "\nLongitude: " + String(lon, 6);

    text += "\nGoogle Maps: ";
    text += "https://maps.google.com/?q=";
    text += String(lat, 6);
    text += ",";
    text += String(lon, 6);

    Serial.println("[GPS] Manual location retrieved");

} else {

    text += "\nManual location unavailable";

}
          if(!simulation) text += "\nLeave the affected area safely and contact emergency personnel.";
          msg["text"]=text; String b; serializeJson(msg,b);
          int result=https(String("https://api.telegram.org/bot")+BOT+"/sendMessage","POST",b,out);
          if(result==200) {lastAlert=key; Serial.println("[TELEGRAM] Alert sent successfully");}
          else Serial.printf("[TELEGRAM] Alert failed: %d\n",result);
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}


String makeSnapshot() {

    JsonDocument doc;

    doc["status"] = systemStatus;

    doc["flame"] = flameDetected;
    doc["gas"] = gasValue;
    doc["gasDetected"] = gasDetected;

    doc["realFlame"] = realFlame;
    doc["realGas"] = realGas;

    doc["fan"] = fanActive;
    doc["alarm"] = alarmActive;

    doc["threshold"] = GAS_THRESHOLD;

    doc["gpsStatus"] = getGPSStatus();

    doc["gpsValid"] = gpsValid();

    doc["gpsChars"] = gps.charsProcessed();

    doc["satellites"] =
        gps.satellites.isValid()
        ? gps.satellites.value()
        : 0;

    if (gpsValid()) {

        doc["latitude"] = gps.location.lat();
        doc["longitude"] = gps.location.lng();

    } else {

        doc["latitude"] = nullptr;
        doc["longitude"] = nullptr;

    }

    doc["ip"] = WiFi.localIP().toString();

    doc["rssi"] = WiFi.RSSI();

    doc["mode"] =
        demoMode == 0
        ? "LIVE"
        : "DEMONSTRATION";

    String response;

    serializeJson(doc, response);

    return response;
}
void handleData() {
    String response; bool fresh=false;
    if(cloudMutex) { xSemaphoreTake(cloudMutex,portMAX_DELAY); fresh=cloudData.length()>0 && millis()-cloudReceived<15000; if(fresh) response=cloudData; xSemaphoreGive(cloudMutex); }
    if(!fresh) response=makeSnapshot();
    JsonDocument d; deserializeJson(d,response); d["source"]=fresh?"FIREBASE":"LOCAL FALLBACK"; response=""; serializeJson(d,response);
    server.sendHeader("Cache-Control","no-store"); server.send(200,"application/json",response);
}

// ==========================================
// DEMONSTRATION CONTROL
// ==========================================

void handleDemo() {

    if (!server.hasArg("mode")) {

        server.send(
            400,
            "text/plain",
            "Missing mode"
        );

        return;

    }

    String value = server.arg("mode");

    if (value != "0" &&
        value != "1" &&
        value != "2" &&
        value != "3") {

        server.send(
            400,
            "text/plain",
            "Invalid mode"
        );

        return;

    }

    demoMode = value.toInt();

    demoStarted = millis();

    readSensors();

    server.send(
        200,
        "text/plain",
        "OK"
    );
}

// ==========================================
// WIFI RECONNECTION AND IP DISPLAY
// ==========================================

void checkWiFi() {

    if (WiFi.status() == WL_CONNECTED) {

        String currentIP =
            WiFi.localIP().toString();

        if (currentIP != lastIP) {

            lastIP = currentIP;

            // Only print the website IP address

            Serial.print("http://");
            Serial.println(currentIP);

        }

    } else {

        lastIP = "";

        if (millis() - lastWiFiCheck >= 10000) {

            lastWiFiCheck = millis();

            WiFi.reconnect();

        }

    }
}

// ==========================================
// SETUP
// ==========================================


void setup() {

    Serial.begin(115200);

    // Sensor inputs

    pinMode(FLAME, INPUT);
    pinMode(GAS, INPUT);

    // Initialize output states

    digitalWrite(FAN, RELAY_OFF);
    digitalWrite(BUZZER, LOW);

    pinMode(FAN, OUTPUT);
    pinMode(BUZZER, OUTPUT);

    analogReadResolution(12);

    // GPS initialization

    gpsSerial.begin(
        9600,
        SERIAL_8N1,
        GPS_RX,
        GPS_TX
    );

    // Wi-Fi initialization

    WiFi.mode(WIFI_STA);

    WiFi.persistent(false);

    WiFi.setAutoReconnect(true);

    WiFi.begin(
        WIFI_NAME,
        WIFI_PASSWORD
    );

    // Embedded webpage

    server.on("/", HTTP_GET, []() {

        server.send_P(
            200,
            "text/html",
            PAGE
        );

    });

    // Live sensor API

    server.on(
        "/data",
        HTTP_GET,
        handleData
    );

    // Demonstration API

    server.on(
        "/demo",
        HTTP_POST,
        handleDemo
    );

    configTime(0,0,"pool.ntp.org","time.google.com");
    cloudQueue=xQueueCreate(1,sizeof(CloudSnapshot)); cloudMutex=xSemaphoreCreateMutex();
    if(cloudQueue && cloudMutex) xTaskCreate(cloudTask,"cloud",12288,nullptr,1,nullptr);
    server.begin();

    readSensors();
}

// ==========================================
// MAIN LOOP
// ==========================================

void loop() {

    // Receive GPS data continuously

    while (gpsSerial.available()) {

        char c = gpsSerial.read();

        gps.encode(c);

        gpsDataReceived = true;

        lastGPSByte = millis();

    }

    // Read sensors every 200 milliseconds

    if (millis() - lastRead >= 200) {

        lastRead = millis();

        readSensors();
        if(cloudQueue) { CloudSnapshot snap={}; String data=makeSnapshot(); if(data.length()<sizeof(snap.data)) { data.toCharArray(snap.data,sizeof(snap.data)); snap.gas=realAlarm; snap.live=demoMode==0; xQueueOverwrite(cloudQueue,&snap); } }
    }

    // Handle Wi-Fi connection

    checkWiFi();

    // Process web dashboard requests

    server.handleClient();

    delay(2);
}
