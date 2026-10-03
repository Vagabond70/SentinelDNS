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
python3 tests/integration/test_core_contract.py
python3 .opencode/skills/sentineldns-policy/scripts/validate_policies.py config/policies.yaml
```

## Status

Working end-to-end: the core serves DNS and answers the IPC contract, the host serves its
API over it, and study mode (`default: block` + allowlist) is verified by
`tests/integration/test_core_contract.py`. Known-open in `core/`: the build is currently
broken (`udp_listener_test.cpp` has an unclosed brace), the IPC socket is created `0755`
where the contract requires `0600`, and the resolver does not validate the transaction ID or
source address of upstream replies — see [docs/reviews/](docs/reviews/). `ui/` is still empty,
so the product has no UI. The core reads exactly one file (its bootstrap config); policy
reaches it only over IPC.

See [ARCHITECTURE.md](ARCHITECTURE.md), [development setup](docs/development/setup.md),
and [CONTRIBUTING.md](CONTRIBUTING.md).