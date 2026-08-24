# SentinelDNS

SentinelDNS is a local-first, single-user DNS security agent. This repository is a deliberate bootstrap: it defines boundaries and builds, but does **not** implement DNS wire handling, network resolution, AI autonomy, or persistent storage.

## Quick start

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
```

Core query orchestration is `DNS Server → Policy → Cache → Resolver → Threat → Telemetry`. All dependencies are interfaces, so adapters can be tested independently.

See [ARCHITECTURE.md](ARCHITECTURE.md), [development setup](docs/development/setup.md), and [CONTRIBUTING.md](CONTRIBUTING.md).
