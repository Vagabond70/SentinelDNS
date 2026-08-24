# SentinelDNS working guide

## Current progress

Bootstrap architecture is complete. The C++ scaffold compiles with a C++20 compiler, and the scaffold test, OpenAPI structural validation, and agent tool-contract test pass. The repository contains interfaces and placeholders only; no DNS protocol, network resolver, API server, autonomous agent, or persistent store has been implemented.

## Boundaries and ownership

- `core/` is owned by Person 1. Keep it provider-, HTTP-, and OS-agnostic.
- `agent/`, `ui/`, and `docs/` are owned by Person 2.
- `api/` is a shared contract, with Person 2 owning the specification.
- `tests/integration/` is shared.

Do not let the agent access C++ internals or system files. Agent actions must go through the local API contract and its permission model: `READ_ONLY`, `SAFE_WRITE`, and explicitly approved `PRIVILEGED` actions.

## Core implementation rules

Person 1 should preserve the narrow interfaces in `core/include/sentineldns/` and add platform/network behavior as adapters. Keep DNS parsing, sockets, cache storage, configuration parsing, and telemetry sinks outside orchestration classes. Add a real test before claiming behavior works. Retain honest `TODO` markers for unfinished work.

## Verification

From this directory, run:

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
```

If CMake is unavailable, the core scaffold can be smoke-tested with:

```sh
g++ -std=c++20 -Wall -Wextra -Wpedantic -Icore/include core/src/*.cpp core/tests/scaffold_test.cpp -o /tmp/sentineldns-core-test && /tmp/sentineldns-core-test
```
