# SentinelDNS Working Guide

## Project Role

This repository is developed by two people:

* **Person 1 — C++ Core:** DNS engine and systems/networking implementation.
* **Person 2 — Agent/Platform:** AI agent, local API, UI/CLI, configuration, repository tooling, CI, and documentation.

You are the **Person 2 coding agent** unless explicitly instructed otherwise.

## Hard Ownership Boundaries

### Person 1 owns `core/`

The following are strictly Person 1's responsibilities:

* DNS packet parsing and encoding
* UDP/TCP DNS transport
* DNS resolver and upstream communication
* DNS cache implementation and TTL/eviction behavior
* Policy engine implementation
* Threat engine implementation
* Core telemetry implementation
* Core networking/system integration
* C++ performance optimization

**Do not implement, modify, refactor, or debug these components.**

Do not modify files under:

```text
core/
```

unless both developers explicitly agree to a contract/interface change.

If unfinished work is discovered in `core/`, report it to Person 1 rather than implementing it.

### Person 2 owns

```text
agent/
ui/
docs/
scripts/
.github/
```

Person 2 also owns the specification for:

```text
api/
```

### Shared

```text
tests/integration/
```

Integration tests may be created or updated by either developer, but tests must interact with the C++ core through documented interfaces or the local API. Do not modify `core/` merely to make an integration test pass.

## Agent Boundary

The AI agent must never:

* access or modify C++ internals
* directly modify core state
* edit system DNS configuration
* edit firewall configuration
* modify system files
* restart or reconfigure services directly
* bypass the local API
* claim an action succeeded without receiving a successful API result

The agent interacts with SentinelDNS through the local API and registered tools only.

## API Permission Model

Tools use:

```text
READ_ONLY
SAFE_WRITE
PRIVILEGED
```

Privileged actions require explicit host-verified approval.

Mutating agent actions follow:

```text
PROPOSED
→ APPROVED
→ EXECUTING
→ COMPLETED
```

or:

```text
→ FAILED
```

The LLM cannot approve its own action.

`POST /api/v1/test/upstream` is `READ_ONLY`.

## Core Architecture Contract

The intended DNS lifecycle is:

```text
Normalize / Validate
        ↓
Policy
        ↓
Threat
        ↓
Cache
        ↓
Resolver
        ↓
Cache Store
        ↓
Telemetry
        ↓
Response
```

Policy or threat denial must occur before cache access or upstream resolution.

`ICache` contains only TTL-bound DNS answers. Security decisions and blocked responses are not stored in the DNS answer cache.

`DnsServer::handle()` is orchestration scaffolding, not DNS wire-protocol implementation.

## Development Rules

* Keep changes within your ownership area.
* Prefer small, reviewable commits.
* Do not silently expand scope.
* Do not implement placeholder TODOs outside your ownership.
* Add real tests before claiming functionality works.
* Keep unfinished behavior explicitly marked as `TODO`.
* Update API documentation when changing the API contract.
* Coordinate any cross-boundary change with Person 1.

## Verification

Run from the repository root:

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
```

If CMake is unavailable:

```sh
g++ -std=c++20 -Wall -Wextra -Wpedantic \
  -Icore/include \
  core/src/*.cpp \
  core/tests/scaffold_test.cpp \
  -o /tmp/sentineldns-core-test && \
  /tmp/sentineldns-core-test
```

## When in Doubt

When a task could reasonably belong to either developer:

1. Prefer the existing ownership boundary.
2. Do not modify `core/`.
3. Ask for or document the required interface change.
4. Implement the Agent/Platform side using the existing API contract or a mock.
5. Leave C++ implementation to Person 1.
