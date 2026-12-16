import csv
import json
import urllib.request
import urllib.parse
from pathlib import Path

P = Path(__file__).resolve().parent

CONFIG = P / "config.json"
DATASET = P / "dataset/fire_gas_dataset.csv"

config = json.loads(
    CONFIG.read_text(encoding="utf-8-sig")
)


def request(url, body=None):

    req = urllib.request.Request(
        url,
        data=json.dumps(body).encode()
        if body is not None else None,
        headers={
            "Content-Type": "application/json"
        }
    )

    with urllib.request.urlopen(
        req, timeout=30
    ) as response:

        return json.load(response)


def classify(flame, gas):

    if flame and gas >= 1800:
        return "FIRE_AND_GAS"

    if flame:
        return "FIRE"

    if gas >= 1800:
        return "GAS"

    return "NORMAL"


print("Connecting to Firebase...")

login_url = (
    "https://identitytoolkit.googleapis.com/"
    "v1/accounts:signInWithPassword?"
    + urllib.parse.urlencode({
        "key": config["api_key"]
    })
)

login = request(
    login_url,
    {
        "email": config["email"],
        "password": config["password"],
        "returnSecureToken": True
    }
)

token = login["idToken"]

print("Firebase authentication successful")

url = (
    config["database_url"].rstrip("/")
    + "/fire_gas_system/history.json?"
    + urllib.parse.urlencode({
        "auth": token
    })
)

data = request(url)

if not data:
    raise SystemExit(
        "No Firebase history available."
    )

DATASET.parent.mkdir(
    parents=True,
    exist_ok=True
)

old = {}

if DATASET.exists():

    with DATASET.open(
        newline="",
        encoding="utf-8-sig"
    ) as f:

        old = {
            r["record_id"]: r
            for r in csv.DictReader(f)
            if r.get("record_id")
        }

rows = []

for record_id, value in data.items():

    if not isinstance(value, dict):
        continue

    if value.get("mode") != "LIVE":
        continue

    try:

        raw_flame = str(
            value["realFlame"]
        ).strip().lower()

        if raw_flame not in (
            "true", "false", "1", "0",
            "1.0", "0.0"
        ):
            continue

        flame = raw_flame in (
            "true", "1", "1.0"
        )

        gas = float(value["realGas"])

        if not 0 <= gas <= 4095:
            continue

        gas = int(gas)

    except (ValueError, KeyError, TypeError):
        continue

    previous = old.get(record_id, {})

    previous_label = previous.get(
        "label", ""
    ).strip()

    source = previous.get(
        "label_source", ""
    ).strip()

    if previous_label:

        label = previous_label
        source = source or "UNVERIFIED"

    else:

        label = classify(flame, gas)
        source = "THRESHOLD"

    rows.append({
        "record_id": record_id,
        "updated_at": value.get(
            "updated_at", 0
        ),
        "realFlame": int(flame),
        "realGas": gas,
        "label": label,
        "label_source": source,
        "session": previous.get(
            "session", ""
        )
    })

if not rows:
    raise SystemExit(
        "No valid live sensor records."
    )

rows.sort(
    key=lambda r: r["updated_at"]
)

fields = [
    "record_id",
    "updated_at",
    "realFlame",
    "realGas",
    "label",
    "label_source",
    "session"
]

with DATASET.open(
    "w",
    newline="",
    encoding="utf-8"
) as f:

    writer = csv.DictWriter(
        f,
        fieldnames=fields
    )

    writer.writeheader()
    writer.writerows(rows)

print("=" * 45)
print("DATASET EXPORT COMPLETED")
print("=" * 45)

print("Total records:", len(rows))

for label in [
    "NORMAL",
    "FIRE",
    "GAS",
    "FIRE_AND_GAS"
]:

    count = sum(
        r["label"] == label
        for r in rows
    )

    print(label, ":", count)

print("Dataset saved:", DATASET)
print("Automatic labels are threshold-based.")