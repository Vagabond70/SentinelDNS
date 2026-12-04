# SentinelDNS Content Filter Extension

Cross-browser (Chromium MV3 + Firefox MV3) local-first content filter for **YouTube** and **Instagram**. Built around a fast **System 1** decision pipeline rather than an LLM or multi-step agent: every card and route decision happens locally in sub-millisecond time with zero cloud calls.

## Why System 1 instead of an LLM / agent

- **Sub-millisecond latency:** Scroll feeds and SPA navigations mutate dozens of cards at once; System 1 scores them in under 1 ms without flicker or network stalls.
- **Zero external dependency:** Runs 100% offline inside the extension (no external API keys, no remote weights, no LLM token cost).
- **Predictable tiers:** Explicit structural rules and user keyword/creator profiles always override probabilistic classification.

## Tiered decision pipeline

1. **Tier 0 (`tier0:structural`):** `declarativeNetRequest` redirects + in-page SPA guard + document-start CSS (`early.css`) block `/shorts/*`, `/reels/*`, `/reel/*`, `/explore/*`, Shorts shelves, sponsored cards, and (in Study mode) the YouTube Home algorithmic grid.
2. **Tier 1 (`tier1:profile`):** User-configurable topic packs, custom allow/block keywords (token-boundary matched), and allow/block creator lists.
3. **Tier 2 (`tier2:system1` + optional `tier2:jev-1.14` escalation):** Compact calibrated local model (`assets/models/system1-topic-v1.json`, trained via `ml/train_system1.py` with `numpy`) over signed FNV-1a word/bigram/char-4gram hashed features + structural signals (`2056` dims, ~17 KB). Optionally escalates uncertain Tier 2 cards (or all uncached Tier 2 cards) in a single batched call to TypeSafe AI's **System One (`jev-1.14.0`)** via `https://api.typesafe.ai/v1/systemone` or OpenRouter `https://openrouter.ai/api/alpha/decisions` (`src/classifier/jev_client.js`), falling back seamlessly to the local model when offline or unconfigured. Also includes `src/classifier/onnx_backend.js` as an adapter seam for optional offline `onnxruntime-web` WASM `.onnx` models.

## Build and install

```sh
python3 extension/scripts/build.py          # outputs dist/chromium and dist/firefox
python3 extension/scripts/build.py --zip    # also builds .zip and .xpi archives
```

- **Chromium / Chrome / Brave:** open `chrome://extensions`, enable **Developer mode**, click **Load unpacked**, and select `extension/dist/chromium` (or `extension/` directly).
- **Firefox:** open `about:debugging#/runtime/this-firefox`, click **Load Temporary Add-on...**, and select `extension/dist/firefox/manifest.json`.

## Retrain the System 1 model

```sh
python3 extension/ml/train_system1.py
```

## Verification

```sh
node --test extension/tests/test_classifier.mjs
python3 extension/tests/test_build.py
```
