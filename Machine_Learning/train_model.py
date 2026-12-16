import csv
import json
import random
import collections
from pathlib import Path

P = Path(__file__).resolve().parent

DATASET = P / "dataset/fire_gas_dataset.csv"
MODEL = P / "models/fireguard_model.json"

rng = random.Random(42)

NUM_TREES = 100
MAX_DEPTH = 8

CLASSES = [
    "NORMAL",
    "FIRE",
    "GAS",
    "FIRE_AND_GAS"
]


def impurity(rows):

    n = len(rows)

    if n == 0:
        return 0

    counts = collections.Counter(
        y for x, y in rows
    )

    return 1 - sum(
        (v / n) ** 2
        for v in counts.values()
    )


def tree(rows, depth=0):

    majority = collections.Counter(
        y for x, y in rows
    ).most_common(1)[0][0]

    if (
        depth >= MAX_DEPTH
        or len(rows) < 4
        or impurity(rows) == 0
    ):

        return {"label": majority}

    best = None
    score = impurity(rows)

    for j in rng.sample(range(2), 2):

        values = sorted(
            set(x[j] for x, y in rows)
        )

        cuts = [
            (a + b) / 2
            for a, b in zip(
                values, values[1:]
            )
        ]

        for threshold in rng.sample(
            cuts, min(32, len(cuts))
        ):

            left = [
                r for r in rows
                if r[0][j] <= threshold
            ]

            right = [
                r for r in rows
                if r[0][j] > threshold
            ]

            if not left or not right:
                continue

            new_score = (
                len(left) * impurity(left)
                + len(right) * impurity(right)
            ) / len(rows)

            if new_score < score:

                score = new_score

                best = (
                    j,
                    threshold,
                    left,
                    right
                )

    if best is None:
        return {"label": majority}

    j, threshold, left, right = best

    return {
        "feature": j,
        "threshold": threshold,
        "left": tree(left, depth + 1),
        "right": tree(right, depth + 1)
    }


def predict(t, x):

    while "label" not in t:

        if x[t["feature"]] <= t["threshold"]:
            t = t["left"]

        else:
            t = t["right"]

    return t["label"]


print("=" * 50)
print("FIREGUARD RANDOM FOREST TRAINING")
print("=" * 50)

if not DATASET.exists():

    raise SystemExit(
        "Export Firebase dataset first."
    )

records = []

with DATASET.open(
    newline="",
    encoding="utf-8-sig"
) as f:

    for r in csv.DictReader(f):

        try:

            label = r.get(
                "label", ""
            ).strip().upper()

            if label not in CLASSES:
                continue

            raw = str(
                r["realFlame"]
            ).strip().lower()

            if raw not in (
                "true", "false",
                "1", "0", "1.0", "0.0"
            ):
                continue

            flame = float(
                raw in ("true", "1", "1.0")
            )

            gas = float(r["realGas"])

            if not 0 <= gas <= 4095:
                continue

            records.append({
                "x": [flame, gas],
                "label": label,
                "session": r.get(
                    "session", ""
                ).strip(),
                "source": r.get(
                    "label_source", "UNVERIFIED"
                )
            })

        except (
            ValueError,
            KeyError,
            TypeError
        ):
            continue

if len(records) < 20:

    raise SystemExit(
        "Collect at least 20 valid records."
    )

classes = sorted(
    set(r["label"] for r in records)
)

counts = collections.Counter(
    r["label"] for r in records
)

print("Total records:", len(records))
print("Available classes:", classes)

for label in CLASSES:
    print(label, ":", counts[label])

rows = [
    (r["x"], r["label"])
    for r in records
]

verified = all(
    r["source"] == "VERIFIED"
    and r["session"]
    for r in records
)

accuracy = None
test_count = 0

# Evaluate only independently labelled sessions.

if verified and len(classes) >= 2:

    sessions = sorted(
        set(r["session"] for r in records)
    )

    for _ in range(200):

        rng.shuffle(sessions)

        test_sessions = set(
            sessions[
                :max(1, len(sessions) // 4)
            ]
        )

        tr = [
            (r["x"], r["label"])
            for r in records
            if r["session"] not in test_sessions
        ]

        te = [
            (r["x"], r["label"])
            for r in records
            if r["session"] in test_sessions
        ]

        if (
            set(y for x, y in tr)
            == set(y for x, y in te)
            == set(classes)
        ):

            evaluation_forest = [
                tree(
                    rng.choices(tr, k=len(tr))
                )
                for _ in range(NUM_TREES)
            ]

            correct = 0

            for x, actual in te:

                votes = [
                    predict(t, x)
                    for t in evaluation_forest
                ]

                result = collections.Counter(
                    votes
                ).most_common(1)[0][0]

                correct += result == actual

            accuracy = correct / len(te)
            test_count = len(te)

            break

print("\nTraining model...")

forest = []

for i in range(NUM_TREES):

    sample = rng.choices(
        rows, k=len(rows)
    )

    forest.append(tree(sample))

    if (i + 1) % 10 == 0:

        print(
            f"Training: {i + 1}/{NUM_TREES}"
        )

missing = [
    c for c in CLASSES
    if c not in classes
]

model_data = {
    "algorithm": "Random Forest",
    "features": [
        "realFlame",
        "realGas"
    ],
    "classes": classes,
    "missing_classes": missing,
    "class_counts": dict(counts),
    "accuracy": accuracy,
    "training_samples": len(rows),
    "testing_samples": test_count,
    "num_trees": NUM_TREES,
    "label_type": (
        "VERIFIED"
        if verified
        else "DEMONSTRATION"
    ),
    "trees": forest
}

MODEL.parent.mkdir(
    parents=True,
    exist_ok=True
)

temporary = MODEL.with_suffix(".tmp")

temporary.write_text(
    json.dumps(model_data),
    encoding="utf-8"
)

temporary.replace(MODEL)

print("\n" + "=" * 50)
print("MODEL SAVED SUCCESSFULLY")
print("=" * 50)

print("Training samples:", len(rows))
print("Trained classes:", classes)

if accuracy is not None:

    print(f"Accuracy: {accuracy:.2%}")

else:

    print(
        "Accuracy: Not independently validated"
    )

if missing:

    print(
        "LIMITED MODEL. Missing classes:",
        missing
    )

print("Model saved:", MODEL)