# SentinelDNS

Local-first, single-user DNS security agent. A small C++ core owns DNS runtime state; a
local control-plane host supervises it over a Unix socket and serves a read-only
diagnostics API. Policy is a reviewed, git-tracked file: an editing agent proposes, a human
merges — never an API write.

## Architecture

- `core/` — C++20 library (no binary): DNS wire parse/encode, TTL-bound answer cache,
  policy matching, config loading. `resolver.cpp`, `telemetry.cpp`, and `threat_engine.cpp`
  are stubs. Orchestration is fixed: `policy → threat → cache → resolve → cache store →
  telemetry`; a `BLOCK` from policy or threat skips cache lookup and resolution.
- `host/` — Python control plane: serves the HTTP API (read-only diagnostics plus one gated
  `POST /api/v1/cache/flush`) and talks to the core per [docs/api/ipc.md](docs/api/ipc.md)
  (NDJSON over a 0600 Unix socket). It runs today and reports a degraded state until the
  core binary exists.
- `agent/` — the editing-agent toolset. Policy changes are edits to `config/policies.yaml`
  via the `sentineldns-policy` skill, validated locally, merged through git review.
- `api/` + `docs/` — the shared contracts (`api/openapi.yaml`, `docs/api/ipc.md`).

Two policy modes share one schema (`default` + `{action, pattern, reason}` rules): **study
mode** (`default: block` + allowlist, the committed `config/policies.yaml`) and **security
mode** (`default: allow` + blocklist).

## Quick start

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
python3 host/tests/test_server.py
python3 .opencode/skills/sentineldns-policy/scripts/validate_policies.py config/policies.yaml
```

## Status

Implemented and tested: DNS wire parse/encode, answer cache, policy engine, config loading
(C++); the host HTTP API, approval gate, and core IPC client (Python); the policy skill and
validator. Not yet: a runnable core binary (library only), resolver, threat engine,
telemetry, and `ui/` — end-to-end DNS is still unrunnable by design. The core reads exactly
one file (its bootstrap config); policy reaches it only over IPC.

See [ARCHITECTURE.md](ARCHITECTURE.md), [development setup](docs/development/setup.md),
and [CONTRIBUTING.md](CONTRIBUTING.md).