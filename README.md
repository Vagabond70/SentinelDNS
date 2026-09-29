# SentinelDNS

SentinelDNS is a local-first, single-user DNS security agent. This repository is a deliberate bootstrap: it defines boundaries and builds, but does **not** implement a DNS listener, network resolution, AI autonomy, or persistent storage. DNS wire parse/encode, the answer cache, policy matching, and configuration loading are implemented and tested; `resolver.cpp`, `telemetry.cpp`, and `threat_engine.cpp` are still stubs.

## Quick start

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
python3 host/tests/test_server.py
```

The control-plane host (`host/`) serves the read-only diagnostics API plus a gated
`POST /api/v1/cache/flush`, talking to the core over a Unix socket per
[docs/api/ipc.md](docs/api/ipc.md); without a core binary it reports a degraded state.

Core query orchestration is `DNS Server → Policy → Threat → Cache → Resolver → Cache store → Telemetry`, so a `BLOCK` from either policy or threat skips cache lookup, resolution, and answer caching. All dependencies are interfaces, so adapters can be tested independently.

See [ARCHITECTURE.md](ARCHITECTURE.md), [development setup](docs/development/setup.md), and [CONTRIBUTING.md](CONTRIBUTING.md).
