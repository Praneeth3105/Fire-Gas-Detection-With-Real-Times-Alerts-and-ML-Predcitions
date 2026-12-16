
import csv
import json
import time
import math
import threading
import subprocess
import sys
import collections
import urllib.request
import urllib.parse
import urllib.error

from pathlib import Path
from http.server import (
    BaseHTTPRequestHandler,
    ThreadingHTTPServer
)

# ==========================================
# CONFIGURATION
# ==========================================

P = Path(__file__).resolve().parent

CSV = P / "dataset/fire_gas_dataset.csv"
MODEL = P / "models/fireguard_model.json"
CONFIG = P / "config.json"

HOST = "127.0.0.1"
PORT = 8081

GAS_THRESHOLD = 1800

CLASSES = [
    "NORMAL",
    "FIRE",
    "GAS",
    "FIRE_AND_GAS"
]

lock = threading.Lock()
cache_lock = threading.Lock()
auth_lock = threading.Lock()

token = None
status = "System ready"

cache = {
    "data": {},
    "connection": "Connecting to Firebase",
    "ok": False
}


# ==========================================
# FIREBASE HTTP REQUEST
# ==========================================

def request(url, body=None, method=None):

    req = urllib.request.Request(
        url,
        method=method,
        data=(
            json.dumps(body).encode("utf-8")
            if body is not None
            else None
        ),
        headers={
            "Content-Type": "application/json"
        }
    )

    with urllib.request.urlopen(
        req,
        timeout=12
    ) as response:

        return json.load(response)


# ==========================================
# FIREBASE AUTHENTICATION
# ==========================================

def firebase(path="current", body=None):

    global token

    config = json.loads(
        CONFIG.read_text(
            encoding="utf-8-sig"
        )
    )

    with auth_lock:

        for attempt in range(2):

            if not token:

                login_url = (
                    "https://identitytoolkit.googleapis.com/"
                    "v1/accounts:signInWithPassword?"
                    + urllib.parse.urlencode({
                        "key": config["api_key"]
                    })
                )

                result = request(
                    login_url,
                    {
                        "email": config["email"],
                        "password": config["password"],
                        "returnSecureToken": True
                    },
                    "POST"
                )

                token = result["idToken"]

            url = (
                config["database_url"].rstrip("/")
                + "/fire_gas_system/"
                + path
                + ".json?"
                + urllib.parse.urlencode({
                    "auth": token
                })
            )

            try:

                return request(
                    url,
                    body,
                    "PUT" if body is not None else "GET"
                )

            except urllib.error.HTTPError as e:

                if e.code not in (401, 403) or attempt:

                    raise

                token = None


# ==========================================
# MANUAL GPS LOCATION
# ==========================================

def validate_location(data):

    name = str(
        data.get("name", "")
    ).strip()[:120]

    if not name:

        raise ValueError(
            "Enter installation name"
        )

    lat = float(data["latitude"])
    lon = float(data["longitude"])

    if (
        not math.isfinite(lat)
        or not math.isfinite(lon)
        or not -90 <= lat <= 90
        or not -180 <= lon <= 180
    ):

        raise ValueError(
            "Invalid latitude or longitude"
        )

    return {
        "mode": "manual",
        "name": name,
        "latitude": lat,
        "longitude": lon
    }


def get_location():

    data = firebase(
        "location_settings"
    )

    if not isinstance(data, dict):

        return None

    return validate_location(data)


def save_location(data):

    location = validate_location(data)

    firebase(
        "location_settings",
        location
    )

    return location


# ==========================================
# BACKGROUND FIREBASE MONITORING
# ==========================================

def poll():

    while True:

        try:

            data = firebase("current")

            if not isinstance(data, dict):

                raise ValueError(
                    "No device data"
                )

            with cache_lock:

                cache.update({
                    "data": data,
                    "connection":
                        "Firebase Connected",
                    "ok": True
                })

        except Exception as e:

            with cache_lock:

                cache.update({
                    "connection":
                        "Firebase Error: "
                        + type(e).__name__,
                    "ok": False
                })

        time.sleep(2)


# ==========================================
# SENSOR RULE
# ==========================================

def rule(flame, gas):

    if flame and gas >= GAS_THRESHOLD:

        return "FIRE_AND_GAS"

    if flame:

        return "FIRE"

    if gas >= GAS_THRESHOLD:

        return "GAS"

    return "NORMAL"


# ==========================================
# LOAD RANDOM FOREST MODEL
# ==========================================

def model():

    if not MODEL.exists():

        return {}

    return json.loads(
        MODEL.read_text(
            encoding="utf-8"
        )
    )


# ==========================================
# ML PREDICTION
# ==========================================

def predict(flame, gas, m):

    if (
        type(flame) is not bool
        or not math.isfinite(gas)
        or not 0 <= gas <= 4095
    ):

        return "INVALID INPUT", None

    classes = m.get("classes", [])
    trees = m.get("trees", [])

    if not trees:

        return "NOT TRAINED", None

    if len(classes) < 2:

        return "INSUFFICIENT CLASS DATA", None

    if rule(flame, gas) not in classes:

        return "UNSUPPORTED CONDITION", None

    features = [
        float(flame),
        float(gas)
    ]

    votes = []

    for tree in trees:

        node = tree

        while "label" not in node:

            feature = node["feature"]

            threshold = node["threshold"]

            if features[feature] <= threshold:

                node = node["left"]

            else:

                node = node["right"]

        votes.append(
            node["label"]
        )

    label, count = collections.Counter(
        votes
    ).most_common(1)[0]

    agreement = round(
        100 * count / len(votes),
        2
    )

    return label, agreement


# ==========================================
# DATASET STATISTICS
# ==========================================

def dataset_stats():

    counts = dict.fromkeys(
        CLASSES,
        0
    )

    total = 0

    if CSV.exists():

        with CSV.open(
            encoding="utf-8-sig",
            newline=""
        ) as f:

            for row in csv.DictReader(f):

                total += 1

                label = row.get(
                    "label", ""
                ).strip().upper()

                if label in counts:

                    counts[label] += 1

    return total, counts


# ==========================================
# BACKGROUND TASKS
# ==========================================

def job(scripts):

    global status

    logs = []

    try:

        for script in scripts:

            status = (
                "Running " + script
            )

            result = subprocess.run(
                [
                    sys.executable,
                    str(P / script)
                ],
                cwd=P,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=600
            )

            logs.append(
                result.stdout or ""
            )

            if result.stderr:

                logs.append(
                    result.stderr
                )

            if result.returncode:

                logs.append(
                    "Task failed"
                )

                break

        else:

            logs.append(
                "Task completed successfully"
            )

        status = "\n".join(logs)

    except Exception as e:

        status = (
            "Task failed: "
            + type(e).__name__
        )

    finally:

        lock.release()


# ==========================================
# DASHBOARD STATE
# ==========================================

def state():

    with cache_lock:

        s = dict(cache)

    d = s["data"]

    timestamp = d.get(
        "updated_at"
    )

    age = (
        round(
            time.time() - timestamp / 1000,
            1
        )
        if isinstance(
            timestamp,
            (int, float)
        )
        else None
    )

    fresh = bool(
        s.get("ok")
        and age is not None
        and -5 <= age <= 30
    )

    try:

        m = model()

    except Exception:

        m = {}

    try:

        total, counts = dataset_stats()

    except Exception:

        total = 0
        counts = dict.fromkeys(
            CLASSES,
            0
        )

    prediction = "WAITING FOR LIVE DATA"

    votes = None

    sensor_rule = "UNAVAILABLE"

    if fresh:

        try:

            flame = d["realFlame"]

            gas = float(
                d["realGas"]
            )

            if (
                type(flame) is not bool
                or not math.isfinite(gas)
                or not 0 <= gas <= 4095
            ):

                raise ValueError()

            sensor_rule = rule(
                flame,
                gas
            )

            if d.get("mode") == "LIVE":

                prediction, votes = predict(
                    flame,
                    gas,
                    m
                )

            elif (
                d.get("mode")
                == "DEMONSTRATION"
            ):

                prediction = (
                    "PAUSED DURING TEST MODE"
                )

        except Exception:

            prediction = (
                "INVALID SENSOR OR MODEL DATA"
            )

    return {
        "data": d,
        "connection": s["connection"],
        "fresh": fresh,
        "age": age,
        "prediction": prediction,
        "sensor_rule": sensor_rule,
        "votes": votes,
        "model": {
            k: v
            for k, v in m.items()
            if k != "trees"
        },
        "total": total,
        "counts": counts,
        "log": status,
        "busy": lock.locked()
    }


# ==========================================
# DASHBOARD HTML
# ==========================================

PAGE = r"""
<!DOCTYPE html>
<html lang="en">

<head>

<meta charset="UTF-8">

<meta name="viewport"
content="width=device-width,initial-scale=1">

<title>FireGuard AI</title>

<style>

* {
    box-sizing: border-box;
}

body {
    margin: 0;
    background: #080e1a;
    color: #e2e8f0;
    font-family: Arial, sans-serif;
}

header {
    padding: 25px 5%;
    background: #111827;
    border-bottom: 1px solid #29364b;
}

header h1 {
    color: #fb923c;
    margin: 0;
    font-size: 32px;
}

header p {
    color: #94a3b8;
    margin-bottom: 0;
}

main {
    max-width: 1400px;
    margin: auto;
    padding: 24px;
}

section {
    background: #142033;
    border: 1px solid #29364b;
    border-radius: 14px;
    padding: 22px;
    margin-bottom: 18px;
}

.grid {
    display: grid;
    grid-template-columns:
        repeat(auto-fit,minmax(270px,1fr));
    gap: 16px;
}

h2 {
    font-size: 19px;
    margin: 0 0 15px;
}

p, small {
    color: #a5b4c8;
    line-height: 1.6;
}

.value {
    font-size: 25px;
    font-weight: bold;
    overflow-wrap: anywhere;
}

.line {
    display: flex;
    justify-content: space-between;
    gap: 12px;
    padding: 12px 0;
    border-bottom: 1px solid #29364b;
}

.line b {
    text-align: right;
    overflow-wrap: anywhere;
}

button, a.button {
    background: #2563eb;
    color: white;
    border: none;
    border-radius: 8px;
    padding: 13px 18px;
    margin: 5px 2px;
    cursor: pointer;
    font-weight: bold;
    text-decoration: none;
    display: inline-block;
}

button:hover {
    background: #1d4ed8;
}

button:disabled {
    opacity: .5;
    cursor: wait;
}

.train {
    background: #15803d;
}

input, select {
    background: #080e1a;
    color: white;
    border: 1px solid #475569;
    padding: 12px;
    border-radius: 8px;
    width: 100%;
    margin: 8px 0 15px;
}

pre {
    background: #080e1a;
    padding: 16px;
    border-radius: 10px;
    color: #86efac;
    white-space: pre-wrap;
    overflow-wrap: anywhere;
    max-height: 350px;
    overflow: auto;
}

a {
    color: #93c5fd;
}

.bar {
    height: 9px;
    background: #29364b;
    border-radius: 6px;
    overflow: hidden;
    margin: 8px 0 16px;
}

.fill {
    height: 100%;
    background: #60a5fa;
}

.good {
    color: #4ade80;
}

.warn {
    color: #fbbf24;
}

.bad {
    color: #fb7185;
}

.blue {
    color: #60a5fa;
}

.location-box {
    background: #080e1a;
    border: 1px solid #334155;
    padding: 18px;
    border-radius: 10px;
    margin-top: 15px;
}

[hidden] {
    display: none !important;
}

footer {
    text-align: center;
    color: #64748b;
    padding: 20px;
}

</style>

</head>

<body>

<header>

<h1>FireGuard AI</h1>

<p>
IoT Fire and Gas Detection |
Random Forest | Firebase | Telegram
</p>

</header>

<main>

<!-- DEVICE STATUS -->

<section>

<div id="connection" class="value warn">
Connecting to Firebase...
</div>

<p id="timestamp">
Waiting for sensor data
</p>

<div id="condition" class="value">
Waiting...
</div>

<p id="mode"></p>

</section>

<!-- SENSOR READINGS -->

<div class="grid">

<section>

<h2>Physical Sensor Readings</h2>

<div id="physical"></div>

</section>

<section>

<h2>Effective Device State</h2>

<div id="effective"></div>

<small>
Includes ESP32 test mode readings.
</small>

</section>

</div>

<!-- MACHINE LEARNING -->

<div class="grid">

<section>

<h2>Live ML Prediction</h2>

<div class="value" id="prediction">
Waiting...
</div>

<p id="votes"></p>

<p id="sensorRule"></p>

<small>
ML is advisory. Test mode readings are
excluded from live prediction and training.
</small>

</section>

<section>

<h2>Model Performance</h2>

<div id="model"></div>

</section>

</div>

<!-- CONTROLS -->

<section>

<h2>Controls</h2>

<button class="task"
onclick="task('export')">

Export Firebase Data

</button>

<button class="task train"
onclick="task('train')">

Train Model

</button>

<button onclick="refresh()">

Refresh Now

</button>

<button class="task"
onclick="task('telegram')">

Test Telegram

</button>

<a class="button"
href="/csv"
download="fire_gas_dataset.csv">

Download CSV

</a>

</section>

<!-- DATASET AND MANUAL PREDICTION -->

<div class="grid">

<section>

<h2>Dataset Distribution</h2>

<div id="counts"></div>

</section>

<section>

<h2>Manual ML Prediction</h2>

<label>Flame Sensor</label>

<select id="flame">

<option value="0">
Clear
</option>

<option value="1">
Detected
</option>

</select>

<label>Gas ADC (0 - 4095)</label>

<input id="gas"
type="number"
min="0"
max="4095"
value="800">

<button onclick="manual()">

Predict Condition

</button>

<p id="manual"></p>

</section>

</div>

<!-- MANUAL GPS SETTINGS -->

<section>

<h2>Manual GPS Location Settings</h2>

<p>
Set the installation location used
for Firebase and ESP32 Telegram alerts.
The physical GPS module is not required
for this location.
</p>

<div class="line">

<span>Location Mode</span>

<b class="good">
Manual Location Only
</b>

</div>

<br>

<label>Installation Name</label>

<input id="locname"
maxlength="120"
placeholder="Enter installation name">

<div class="grid">

<div>

<label>Latitude</label>

<input id="lat"
type="number"
step="any"
min="-90"
max="90"
placeholder="Enter latitude">

</div>

<div>

<label>Longitude</label>

<input id="lon"
type="number"
step="any"
min="-180"
max="180"
placeholder="Enter longitude">

</div>

</div>

<button id="saveButton"
onclick="saveLocation()">

Save Location to Firebase

</button>

<button id="loadButton"
onclick="loadLocation()">

Load Saved Location

</button>

<button onclick="previewLocation()">

Preview Entered Location

</button>

<p id="locmsg" class="warn">

Loading saved location...

</p>

<div class="location-box">

<h2>Saved Installation Location</h2>

<div class="value good"
id="savedName">

Not configured

</div>

<div class="line">

<span>Latitude</span>

<b id="savedLat">--</b>

</div>

<div class="line">

<span>Longitude</span>

<b id="savedLon">--</b>

</div>

<div class="line">

<span>Location Source</span>

<b id="locsource">Unavailable</b>

</div>

<div class="line">

<span>Hardware GPS Status</span>

<b id="gps" class="warn">
Waiting...
</b>

</div>

<br>

<a id="map"
class="button"
target="_blank"
rel="noopener noreferrer"
hidden>

Open Saved Location on Google Maps

</a>

<p>
Manual coordinates represent the configured
installation address, not a live GPS position.
</p>

</div>

</section>

<!-- SYSTEM ACTIVITY -->

<section>

<h2>System Activity</h2>

<pre id="log">
System ready...
</pre>

</section>

<section>

<h2>ML Information</h2>

<p>
Threshold-labelled training data demonstrates
the classification workflow. Tree agreement
is not measured real-world accuracy.
Emergency alerts remain independent of ML.
</p>

</section>

</main>

<footer>

FireGuard AI | ESP32 | Firebase |
Random Forest | Telegram

</footer>

<script>

// ======================================
// COMMON FUNCTIONS
// ======================================

const el = id =>
    document.getElementById(id);

const set = (id, value) => {

    el(id).textContent = value ?? "--";

};

const flag = (value, yes, no) => {

    return typeof value === "boolean"
        ? (value ? yes : no)
        : "--";

};

function rows(id, items) {

    el(id).replaceChildren();

    for (
        const [key, value]
        of Object.entries(items)
    ) {

        const row =
            document.createElement("div");

        const label =
            document.createElement("span");

        const result =
            document.createElement("b");

        row.className = "line";

        label.textContent = key;

        result.textContent =
            value ?? "--";

        row.append(label, result);

        el(id).append(row);

    }

}


// ======================================
// LIVE DATA REFRESH
// ======================================

let refreshing = false;

async function refresh() {

    if (refreshing) return;

    refreshing = true;

    try {

        const response = await fetch(
            "/state",
            {cache: "no-store"}
        );

        if (!response.ok) {

            throw Error("Request failed");

        }

        const s = await response.json();

        const d = s.data || {};

        const m = s.model || {};

        set(
            "connection",

            s.connection +
            (
                s.fresh
                ? " | FRESH"
                : " | STALE / UNAVAILABLE"
            )
        );

        el("connection").className =
            "value " +
            (s.fresh ? "good" : "warn");

        set(
            "timestamp",

            d.updated_at
            ? "Last update: " +
              new Date(
                  d.updated_at
              ).toLocaleString() +
              " | Age: " +
              s.age + " seconds"
            : "No device timestamp"
        );

        set(
            "mode",

            d.mode === "DEMONSTRATION"
            ? "TEST MODE - Not a real emergency"
            : d.mode
        );

        set(
            "condition",

            s.fresh
            ? d.status || "Status unavailable"
            : "STALE / UNAVAILABLE"
        );

        el("condition").className =
            "value " +
            (
                !s.fresh
                || d.mode === "DEMONSTRATION"
                ? "warn"
                : d.alarm
                ? "bad"
                : "good"
            );

        rows("physical", {

            "Real Gas ADC":
                d.realGas,

            "Real Flame":
                flag(
                    d.realFlame,
                    "DETECTED",
                    "CLEAR"
                )

        });

        rows("effective", {

            "Effective Gas ADC":
                d.gas,

            "Flame Detection":
                flag(
                    d.flame,
                    "DETECTED",
                    "CLEAR"
                ),

            "Gas Detection":
                flag(
                    d.gasDetected,
                    "DETECTED",
                    "CLEAR"
                ),

            "Buzzer":
                flag(
                    d.alarm,
                    "ON",
                    "OFF"
                ),

            "Exhaust Fan":
                flag(
                    d.fan,
                    "ON",
                    "OFF"
                )

        });

        set(
            "prediction",
            s.prediction
        );

        el("prediction").className =
            "value " +
            (
                s.prediction === "NORMAL"
                ? "good"
                : [
                    "FIRE",
                    "GAS",
                    "FIRE_AND_GAS"
                  ].includes(s.prediction)
                ? "bad"
                : "warn"
            );

        set(
            "votes",

            s.votes == null
            ? "Tree agreement unavailable"
            : "Tree agreement: " +
              s.votes + "%"
        );

        set(
            "sensorRule",
            "Physical sensor rule: " +
            s.sensor_rule
        );

        rows("model", {

            "Algorithm":
                "Random Forest",

            "Decision Trees":
                m.num_trees,

            "Training Samples":
                m.training_samples,

            "Trained Classes":
                (m.classes || []).join(", "),

            "Label Type":
                m.label_type,

            "Accuracy":
                m.accuracy == null
                ? "Not independently validated"
                : (m.accuracy * 100)
                  .toFixed(2) + "%"

        });

        el("counts").replaceChildren();

        const colors = {

            NORMAL: "#22c55e",

            FIRE: "#ef4444",

            GAS: "#f59e0b",

            FIRE_AND_GAS: "#a855f7"

        };

        for (
            const [name, count]
            of Object.entries(s.counts)
        ) {

            const label =
                document.createElement("div");

            const bar =
                document.createElement("div");

            const fill =
                document.createElement("div");

            label.textContent =
                name + ": " +
                count + " / " + s.total;

            bar.className = "bar";

            fill.className = "fill";

            fill.style.background =
                colors[name];

            fill.style.width =
                100 * count /
                Math.max(1, s.total) + "%";

            bar.append(fill);

            el("counts").append(
                label,
                bar
            );

        }

        // Hardware GPS status is separate.
        // Never overwrite the saved location.

        set(
            "gps",
            (
                s.fresh
                ? ""
                : "STALE - "
            ) +
            (
                d.gpsStatus
                || "Unavailable"
            )
        );

        set(
            "log",
            s.log
        );

        document.querySelectorAll(
            ".task"
        ).forEach(
            button =>
                button.disabled = s.busy
        );

    } catch (e) {

        set(
            "connection",
            "Dashboard connection interrupted"
        );

        el("connection").className =
            "value warn";

        set(
            "condition",
            "UNAVAILABLE"
        );

        set(
            "prediction",
            "UNAVAILABLE"
        );

        set(
            "gps",
            "Current hardware status unavailable"
        );

    } finally {

        refreshing = false;

    }

}


// ======================================
// ML TASKS
// ======================================

async function task(name) {

    try {

        const response = await fetch(
            "/" + name,
            {method: "POST"}
        );

        set(
            "log",
            await response.text()
        );

        refresh();

    } catch (e) {

        set(
            "log",
            "Task request failed"
        );

    }

}


// ======================================
// MANUAL ML PREDICTION
// ======================================

async function manual() {

    const raw = el("gas").value;

    const gas = Number(raw);

    if (
        !raw.trim()
        || !Number.isFinite(gas)
        || gas < 0
        || gas > 4095
    ) {

        set(
            "manual",
            "Invalid gas ADC value"
        );

        return;

    }

    try {

        const response = await fetch(
            "/predict",
            {
                method: "POST",

                headers: {
                    "Content-Type":
                        "application/json"
                },

                body: JSON.stringify({

                    flame:
                        el("flame").value === "1",

                    gas: gas

                })
            }
        );

        const p = await response.json();

        set(
            "manual",

            "ML: " + p.label +

            " | Sensor rule: " +
            p.rule +

            (
                p.votes == null
                ? ""
                : " | Tree agreement: " +
                  p.votes + "%"
            )
        );

    } catch (e) {

        set(
            "manual",
            "Prediction request failed"
        );

    }

}


// ======================================
// MANUAL GPS LOCATION
// ======================================

let savedLocation = null;

let locationBusy = false;


function validCoordinates(lat, lon) {

    return (

        lat != null &&

        lon != null &&

        String(lat).trim() !== "" &&

        String(lon).trim() !== "" &&

        Number.isFinite(Number(lat)) &&

        Number.isFinite(Number(lon)) &&

        Math.abs(Number(lat)) <= 90 &&

        Math.abs(Number(lon)) <= 180

    );

}


function showSavedLocation(data) {

    if (
        !data
        || !validCoordinates(
            data.latitude,
            data.longitude
        )
    ) {

        savedLocation = null;

        set(
            "savedName",
            "Not configured"
        );

        set("savedLat", "--");

        set("savedLon", "--");

        set(
            "locsource",
            "No valid saved coordinates"
        );

        el("map").hidden = true;

        return;

    }

    savedLocation = data;

    const lat = Number(
        data.latitude
    );

    const lon = Number(
        data.longitude
    );

    set(
        "savedName",
        data.name || "Installation"
    );

    set(
        "savedLat",
        lat.toFixed(6)
    );

    set(
        "savedLon",
        lon.toFixed(6)
    );

    set(
        "locsource",
        "Manual Firebase Location"
    );

    el("map").href =

        "https://maps.google.com/?q=" +

        encodeURIComponent(
            lat + "," + lon
        );

    el("map").hidden = false;

}


function locationButtons(disabled) {

    el("saveButton").disabled =
        disabled;

    el("loadButton").disabled =
        disabled;

}


// ======================================
// LOAD SAVED LOCATION
// ======================================

async function loadLocation() {

    if (locationBusy) return;

    locationBusy = true;

    locationButtons(true);

    set(
        "locmsg",
        "Loading location from Firebase..."
    );

    el("locmsg").className = "warn";

    try {

        const response = await fetch(
            "/location",
            {cache: "no-store"}
        );

        const data = await response.json();

        if (!response.ok) {

            throw Error(
                data.error ||
                "Firebase read failed"
            );

        }

        if (!data) {

            showSavedLocation(null);

            set(
                "locmsg",
                "No saved location found. Enter coordinates and save."
            );

            return;

        }

        if (
            !validCoordinates(
                data.latitude,
                data.longitude
            )
        ) {

            throw Error(
                "Saved coordinates are invalid"
            );

        }

        el("locname").value =
            data.name || "";

        el("lat").value =
            data.latitude;

        el("lon").value =
            data.longitude;

        showSavedLocation(data);

        set(
            "locmsg",
            "Saved location loaded successfully"
        );

        el("locmsg").className = "good";

    } catch (e) {

        showSavedLocation(null);

        set(
            "locmsg",
            "Location load failed: " +
            e.message
        );

        el("locmsg").className = "bad";

    } finally {

        locationBusy = false;

        locationButtons(false);

    }

}


// ======================================
// SAVE MANUAL LOCATION
// ======================================

async function saveLocation() {

    if (locationBusy) return;

    const name =
        el("locname").value.trim();

    const lat =
        el("lat").value;

    const lon =
        el("lon").value;

    if (!name) {

        set(
            "locmsg",
            "Enter installation name"
        );

        el("locmsg").className = "bad";

        return;

    }

    if (
        !validCoordinates(lat, lon)
    ) {

        set(
            "locmsg",
            "Enter valid latitude and longitude"
        );

        el("locmsg").className = "bad";

        return;

    }

    locationBusy = true;

    locationButtons(true);

    set(
        "locmsg",
        "Saving location to Firebase..."
    );

    el("locmsg").className = "warn";

    try {

        const response = await fetch(
            "/location",
            {
                method: "POST",

                headers: {
                    "Content-Type":
                        "application/json"
                },

                body: JSON.stringify({

                    mode: "manual",

                    name: name,

                    latitude: Number(lat),

                    longitude: Number(lon)

                })
            }
        );

        const data = await response.json();

        if (!response.ok) {

            throw Error(
                data.error ||
                "Firebase save failed"
            );

        }

        showSavedLocation(data);

        set(
            "locmsg",
            "Location saved successfully to Firebase"
        );

        el("locmsg").className = "good";

    } catch (e) {

        set(
            "locmsg",
            "Save failed: " +
            e.message
        );

        el("locmsg").className = "bad";

    } finally {

        locationBusy = false;

        locationButtons(false);

    }

}


// ======================================
// PREVIEW ENTERED COORDINATES
// ======================================

function previewLocation() {

    const lat = el("lat").value;

    const lon = el("lon").value;

    if (
        !validCoordinates(lat, lon)
    ) {

        set(
            "locmsg",
            "Enter valid coordinates first"
        );

        el("locmsg").className = "bad";

        return;

    }

    window.open(

        "https://maps.google.com/?q=" +

        encodeURIComponent(
            Number(lat) + "," + Number(lon)
        ),

        "_blank",

        "noopener,noreferrer"

    );

}


// ======================================
// START WEBSITE
// ======================================

loadLocation();

refresh();

setInterval(refresh, 2000);

</script>

</body>

</html>
"""


# ==========================================
# HTTP SERVER
# ==========================================

class Handler(BaseHTTPRequestHandler):

    def log_message(self, *args):

        pass

    def send(
        self,
        body,
        content_type="text/plain; charset=utf-8",
        code=200
    ):

        if isinstance(body, str):

            body = body.encode("utf-8")

        try:

            self.send_response(code)

            self.send_header(
                "Content-Type",
                content_type
            )

            self.send_header(
                "Cache-Control",
                "no-store"
            )

            self.send_header(
                "Content-Length",
                str(len(body))
            )

            self.end_headers()

            self.wfile.write(body)

        except (
            ConnectionAbortedError,
            ConnectionResetError,
            BrokenPipeError
        ):

            pass

    def send_json(
        self,
        data,
        code=200
    ):

        self.send(
            json.dumps(data),
            "application/json",
            code
        )

    def read_json(self):

        length = int(
            self.headers.get(
                "Content-Length",
                0
            )
        )

        if not 0 < length <= 4096:

            raise ValueError(
                "Invalid request size"
            )

        return json.loads(
            self.rfile.read(length)
        )

    # ======================================
    # GET REQUESTS
    # ======================================

    def do_GET(self):

        if self.path == "/":

            return self.send(
                PAGE,
                "text/html; charset=utf-8"
            )

        if self.path == "/favicon.ico":

            return self.send(
                b"",
                code=204
            )

        if self.path == "/state":

            return self.send_json(
                state()
            )

        if self.path == "/location":

            try:

                return self.send_json(
                    get_location()
                )

            except urllib.error.HTTPError as e:

                return self.send_json(
                    {
                        "error":
                            "Firebase HTTP "
                            + str(e.code)
                    },
                    502
                )

            except ValueError:

                return self.send_json(
                    {
                        "error":
                            "Invalid saved location"
                    },
                    400
                )

            except Exception as e:

                return self.send_json(
                    {
                        "error":
                            type(e).__name__
                    },
                    502
                )

        if self.path == "/csv":

            if CSV.exists():

                return self.send(
                    CSV.read_bytes(),
                    "text/csv"
                )

            return self.send(
                "Dataset not available",
                code=404
            )

        return self.send(
            "Not found",
            code=404
        )

    # ======================================
    # POST REQUESTS
    # ======================================

    def do_POST(self):

        global status

        # Restrict browser requests to
        # the local dashboard origin.

        origin = self.headers.get(
            "Origin"
        )

        allowed = {
            f"http://{HOST}:{PORT}",
            f"http://localhost:{PORT}"
        }

        if origin and origin not in allowed:

            return self.send(
                "Forbidden",
                code=403
            )

        # SAVE GPS LOCATION

        if self.path == "/location":

            try:

                data = self.read_json()

                saved = save_location(
                    data
                )

                return self.send_json(
                    saved
                )

            except (
                ValueError,
                KeyError,
                TypeError
            ):

                return self.send_json(
                    {
                        "error":
                            "Invalid installation name or coordinates"
                    },
                    400
                )

            except urllib.error.HTTPError as e:

                return self.send_json(
                    {
                        "error":
                            "Firebase HTTP "
                            + str(e.code)
                    },
                    502
                )

            except Exception as e:

                return self.send_json(
                    {
                        "error":
                            type(e).__name__
                    },
                    502
                )

        # MANUAL ML PREDICTION

        if self.path == "/predict":

            try:

                data = self.read_json()

                flame = data["flame"]

                gas = float(
                    data["gas"]
                )

                if (
                    type(flame) is not bool
                    or not math.isfinite(gas)
                    or not 0 <= gas <= 4095
                ):

                    raise ValueError()

                label, votes = predict(
                    flame,
                    gas,
                    model()
                )

                return self.send_json({

                    "label": label,

                    "votes": votes,

                    "rule": rule(
                        flame,
                        gas
                    )

                })

            except Exception:

                return self.send_json(
                    {
                        "label":
                            "INVALID INPUT OR MODEL",

                        "rule": "--",

                        "votes": None
                    },
                    400
                )

        # BACKGROUND TASKS

        scripts = {

            "/export": [
                "export_data.py"
            ],

            "/train": [
                "export_data.py",
                "train_model.py"
            ],

            "/telegram": [
                "test_telegram.py"
            ]

        }

        if self.path not in scripts:

            return self.send(
                "Not found",
                code=404
            )

        if not lock.acquire(False):

            return self.send(
                "Another task is running",
                code=409
            )

        status = "Starting task..."

        threading.Thread(
            target=job,
            args=(
                scripts[self.path],
            ),
            daemon=True
        ).start()

        return self.send(
            "Task started successfully"
        )


# ==========================================
# START DASHBOARD
# ==========================================

if __name__ == "__main__":

    server = ThreadingHTTPServer(
        (HOST, PORT),
        Handler
    )

    threading.Thread(
        target=poll,
        daemon=True
    ).start()

    print("=" * 55)

    print("FIREGUARD AI DASHBOARD")

    print("MANUAL GPS LOCATION ENABLED")

    print("FIREBASE MONITORING ENABLED")

    print("RANDOM FOREST ML ENABLED")

    print("=" * 55)

    print(
        f"Open: http://{HOST}:{PORT}"
    )

    print(
        "Press Ctrl+C to stop the server"
    )

    print("=" * 55)

    try:

        server.serve_forever()

    except KeyboardInterrupt:

        print(
            "\nDashboard stopped successfully."
        )

    finally:

        server.server_close()
