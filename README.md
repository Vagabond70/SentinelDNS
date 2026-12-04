# SentinelDNS

Local-first, single-user DNS security agent. A small C++ core owns DNS runtime state; a
local control-plane host supervises it over a Unix socket and serves a read-only
diagnostics API. Policy is a reviewed, git-tracked file: an editing agent proposes, a human
merges — never an API write.

## Architecture

- `core/` — C++20: a runnable `sentineldns-core` binary plus the library it is built from.
  DNS wire parse/encode, TTL-bound answer cache, policy matching, config loading, a UDP
  listener, an NDJSON IPC server, a UDP resolver, and a telemetry sink. Orchestration is
  fixed: `policy → threat → cache → resolve → cache store → telemetry`; a `BLOCK` from
  policy or threat skips cache lookup and resolution.
- `host/` — Python control plane: serves the HTTP API (read-only diagnostics plus one gated
  `POST /api/v1/cache/flush`) and talks to the core per [docs/api/ipc.md](docs/api/ipc.md)
  (NDJSON over a 0600 Unix socket).
- `agent/` — the editing-agent toolset. Policy changes are edits to `config/policies.yaml`
  via the `sentineldns-policy` skill, validated locally, merged through git review.
- `extension/` — cross-browser (Chromium MV3 + Firefox MV3) content-filter extension using a
  tiered **System 1** pipeline (structural rules, user topic/creator profiles, and a local
  sub-millisecond topic classifier) for in-site YouTube and Instagram filtering.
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
python3 host/tests/test_launch.py
python3 tests/integration/test_core_contract.py
python3 .opencode/skills/sentineldns-policy/scripts/validate_policies.py config/policies.yaml
node --test extension/tests/test_classifier.mjs
python3 extension/tests/test_build.py
```

## Running it on this machine

```sh
./scripts/sentineldns-net.sh start     # start the core in the background
./scripts/sentineldns-net.sh enable    # point this machine's DNS at it
./scripts/sentineldns-net.sh status    # what is running, plus a resolve/blocked check
./scripts/sentineldns-net.sh disable   # restore the original DNS
```

`reload` re-pushes `config/policies.yaml` to the running core over SIGHUP and flushes the
answer cache, so policy edits apply without dropping DNS.

`enable` redirects the system resolver for the default-route interface to the local
core, so every lookup on the machine is filtered by `config/policies.yaml`. It does not
survive a reboot; re-run `start` and `enable` after one. While it is enabled, DNS fails
if the core is not running, so `disable` is the way out.

## Status

Working end-to-end: the core serves DNS and answers the IPC contract, the host serves its
API over it, and study mode (`default: block` + allowlist) is verified by
`tests/integration/test_core_contract.py`. Known-open in `core/`: the UDP listener services
one client at a time, so a slow upstream stalls the rest — see
[docs/reviews/](docs/reviews/). `ui/` is still empty, so the product has no UI. The core
reads exactly one file (its bootstrap config); policy reaches it only over IPC.

See [ARCHITECTURE.md](ARCHITECTURE.md), [development setup](docs/development/setup.md),
and [CONTRIBUTING.md](CONTRIBUTING.md).