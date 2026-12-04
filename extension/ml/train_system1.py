#!/usr/bin/env python3
"""Train the compact System 1 topic/content classifier using pure numpy.

Exports quantized/compact weights to extension/assets/models/system1-topic-v1.json
using the exact same FNV-1a signed feature hashing and structural features as
extension/src/classifier/features.js.
"""
from __future__ import annotations

import json
import math
import pathlib
import re
import numpy as np

ML_DIR = pathlib.Path(__file__).resolve().parent
EXT_ROOT = ML_DIR.parent
DATASET_PATH = ML_DIR / "dataset.json"
OUT_PATH = EXT_ROOT / "assets" / "models" / "system1-topic-v1.json"

HASH_DIM = 2048
STRUCT_DIM = 8
TOTAL_DIM = HASH_DIM + STRUCT_DIM

FNV1A_OFFSET = 0x811C9DC5
FNV1A_PRIME = 0x01000193

CLICKBAIT_RE = re.compile(
    r"\b(you won'?t believe|wait for (it|the end)|watch till|gone wrong|prank|"
    r"try not to laugh|mukbang|asmr|grwm|outfit check|tea spill|exposed|apology video|"
    r"get rich|side hustle|100x|plot twist|zodiac|horoscope|gossip|celebrity|"
    r"meme dump|memes?|compilation|storytime|drama|beef|roast|challenge|haul)\b",
    re.IGNORECASE,
)
STUDY_CUE_RE = re.compile(
    r"\b(lecture|tutorial|course|algorithm|architecture|internals|protocol|kernel|"
    r"compiler|database|networking|security|cryptography|distributed|calculus|"
    r"linear algebra|physics|chemistry|documentation|reference|cheat sheet|diagram|"
    r"theorem|proof|benchmark|debugging|c\+\+|rust|python|typescript|linux|sql|tcp|dns|"
    r"http|ebpf|wasm|kubernetes|docker|postgres|redis|git|fpga|verilog|mit|stanford)\b",
    re.IGNORECASE,
)


def fnv1a_32(text: str) -> int:
    h = FNV1A_OFFSET
    for b in text.encode("utf-8"):
        h = ((h ^ b) * FNV1A_PRIME) & 0xFFFFFFFF
    return h


def tokenize(text: str) -> list[str]:
    return re.findall(r"[a-z0-9][a-z0-9+#._-]*", text.lower())


def extract_features(sample: dict) -> np.ndarray:
    vec = np.zeros(TOTAL_DIM, dtype=np.float32)
    title = sample.get("title") or ""
    author = sample.get("author") or ""
    snippet = sample.get("snippet") or ""
    platform = (sample.get("platform") or "").lower()

    # Weighted field tokens (title carries strongest signal)
    field_specs = (
        (title, 1.5, True),
        (author, 1.0, False),
        (snippet, 0.9, True),
    )

    for text, weight, add_char_grams in field_specs:
        toks = tokenize(text)
        for i, tok in enumerate(toks):
            _add_hash(vec, f"w:{tok}", weight)
            if i + 1 < len(toks):
                _add_hash(vec, f"b:{tok}_{toks[i + 1]}", weight * 0.85)
            if add_char_grams and len(tok) >= 4:
                padded = f"<{tok}>"
                for j in range(len(padded) - 3):
                    _add_hash(vec, f"c:{padded[j:j + 4]}", weight * 0.25)

    if platform:
        _add_hash(vec, f"p:{platform}", 0.5)

    # Structural features at [HASH_DIM .. HASH_DIM + STRUCT_DIM)
    words = re.findall(r"[A-Za-z]{2,}", title)
    all_caps = sum(1 for w in words if w.isupper())
    all_caps_ratio = (all_caps / len(words)) if words else 0.0
    excl_burst = min(title.count("!") + snippet.count("!"), 6) / 6.0
    quest_burst = min(title.count("?") + snippet.count("?"), 4) / 4.0
    hashtag_count = min((title + " " + snippet).count("#"), 6) / 6.0
    combined = f"{title} {author} {snippet}"
    clickbait_hits = min(len(CLICKBAIT_RE.findall(combined)), 4) / 4.0
    study_hits = min(len(STUDY_CUE_RE.findall(combined)), 5) / 5.0
    is_short_or_reel = 1.0 if sample.get("isShort") or sample.get("isReel") else 0.0
    title_len_norm = min(len(title), 120) / 120.0

    struct = np.array(
        [
            all_caps_ratio,
            excl_burst,
            quest_burst,
            hashtag_count,
            clickbait_hits,
            study_hits,
            is_short_or_reel,
            title_len_norm,
        ],
        dtype=np.float32,
    )
    vec[HASH_DIM:] = struct

    # L2-normalize the hashed text slice only so structural cues keep fixed scale
    norm = float(np.linalg.norm(vec[:HASH_DIM]))
    if norm > 1e-8:
        vec[:HASH_DIM] /= norm
    return vec


def _add_hash(vec: np.ndarray, key: str, value: float) -> None:
    h = fnv1a_32(key)
    idx = h & (HASH_DIM - 1)
    sign = -1.0 if ((h >> 11) & 1) else 1.0
    vec[idx] += sign * value


def sigmoid(z: np.ndarray) -> np.ndarray:
    z = np.clip(z, -30.0, 30.0)
    return 1.0 / (1.0 + np.exp(-z))


def fit_logistic(
    X: np.ndarray,
    y: np.ndarray,
    l2: float = 0.003,
    lr: float = 0.8,
    epochs: int = 1200,
) -> tuple[np.ndarray, float]:
    n, d = X.shape
    w = np.zeros(d, dtype=np.float64)
    b = 0.0
    for epoch in range(epochs):
        logits = X @ w + b
        preds = sigmoid(logits)
        err = preds - y
        grad_w = (X.T @ err) / n + l2 * w
        grad_b = float(np.mean(err))
        step = lr / math.sqrt(1.0 + 0.01 * epoch)
        w -= step * grad_w
        b -= step * grad_b
    return w, b


def evaluate_kfold(X: np.ndarray, y: np.ndarray, k: int = 5) -> float:
    rng = np.random.default_rng(42)
    perm = rng.permutation(len(y))
    folds = np.array_split(perm, k)
    correct = 0
    total = 0
    for i in range(k):
        val_idx = folds[i]
        train_idx = np.concatenate([folds[j] for j in range(k) if j != i])
        w, b = fit_logistic(X[train_idx], y[train_idx])
        probs = sigmoid(X[val_idx] @ w + b)
        preds = (probs >= 0.5).astype(np.float64)
        correct += int(np.sum(preds == y[val_idx]))
        total += len(val_idx)
    return correct / total


def main() -> None:
    raw = json.loads(DATASET_PATH.read_text())
    samples = raw["samples"]
    X = np.vstack([extract_features(s) for s in samples]).astype(np.float64)
    y = np.array([float(s["label"]) for s in samples], dtype=np.float64)

    cv_acc = evaluate_kfold(X, y, k=5)
    w, b = fit_logistic(X, y)
    train_probs = sigmoid(X @ w + b)
    train_acc = float(np.mean((train_probs >= 0.5) == y))

    # Round weights to 4 decimal places for compact JSON (~20 KB)
    payload = {
        "schema_version": 1,
        "model_id": "system1-topic-v1",
        "architecture": "fnv1a-ngram-hash+structural-logistic",
        "hash_dim": HASH_DIM,
        "struct_dim": STRUCT_DIM,
        "positive_label": "study",
        "negative_label": "distraction",
        "bias": round(float(b), 6),
        "weights": [round(float(v), 5) for v in w],
        "metrics": {
            "sample_count": len(samples),
            "study_count": int(np.sum(y == 1)),
            "distraction_count": int(np.sum(y == 0)),
            "train_accuracy": round(train_acc, 4),
            "cv5_accuracy": round(cv_acc, 4),
        },
    }

    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    OUT_PATH.write_text(json.dumps(payload, separators=(",", ":")))
    print(
        f"trained {payload['model_id']}: {len(samples)} samples, "
        f"train_acc={train_acc:.4f}, cv5_acc={cv_acc:.4f}, "
        f"bytes={OUT_PATH.stat().st_size}"
    )


if __name__ == "__main__":
    main()
