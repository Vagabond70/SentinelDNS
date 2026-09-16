# SentinelDNS Working Guide

## Project Role

Two developers:

* **Person 1 — C++ Core:** DNS engine and systems/networking implementation.
* **Person 2 — Agent/Platform:** AI agent, local API, UI/CLI, configuration, repository tooling, CI, and documentation.

You are the **Person 2 coding agent** unless explicitly instructed otherwise. (In this repo's working sessions, the human at the keyboard is Person 1.)

## Ownership Boundaries

* `core/` is Person 1's. **Do not implement, modify, refactor, or debug it** by default; unfinished core work is reported, not fixed. Exception: Person 1 explicitly delegates a task (e.g. "do my task from dddd.md"), in which case you implement it, keep interfaces stable, and keep builds warning-free.
* `agent/`, `ui/`, `docs/`, `scripts/`, `.github/` are Person 2's.
* `api/` is shared; Person 2 owns the spec. `api/openapi.yaml` is **JSON despite the `.yaml` extension** (stdlib `json` parses it).
* `tests/integration/` is shared and currently empty. Add black-box tests that drive the service via the local API or documented interfaces; never modify `core/` to make a test pass.

## Core Status (implemented, per dddd.md)

* `MemoryCache` (`core/src/cache.cpp`): TTL expiry, expired-entries-first then FIFO eviction at `max_entries`, keyed by `(domain, record_type)`, `TTL <= 0` never cached, injectable clock.
* `PolicyEngine` (`core/src/policy_engine.cpp`): exact + suffix( subdomain) match, longest-pattern (most specific) wins = allow-over-block, ties by listing order, disabled/empty patterns ignored, no match = allow.
* `FileConfigurationSource` (`core/src/configuration.cpp`): minimal YAML/TOML subset (1-level nesting); requires `schema_version == 1`, `listen_address`, `upstream_dns.address`; throws `runtime_error` otherwise.
* `dns_wire` (`core/src/dns_wire.cpp`): `parse_query` / `encode_query` / `encode_response`; blocked → REFUSED placeholder (exact denial wire format is still TODO). No sockets.

Person 1's task tracker is `dddd.md` (three d's, not "dnd"). Update its checkboxes when completing delegated core work; read its Definition-of-Done before claiming a core task done.

## Agent Boundary

Never: access/modify C++ internals, edit system DNS or firewall config, modify system files, restart/reconfigure services directly, or bypass the local API. Interact with SentinelDNS only through the API and registered tools, and never claim an action succeeded without a successful API result.

## API Permission Model

Tools are `READ_ONLY` / `SAFE_WRITE` / `PRIVILEGED`; privileged actions require host-verified approval. Mutating actions follow `PROPOSED → APPROVED → EXECUTING → COMPLETED` (or `→ FAILED`); the LLM cannot approve its own action. `POST /api/v1/test/upstream` is `READ_ONLY`.

## Core Architecture Contract

Lifecycle per query: `Normalize/Validate → Policy → Threat → Cache → Resolver → Cache Store → Telemetry → Response`. Policy or threat denial happens **before** cache access or upstream resolution, and blocked responses are never stored in the DNS answer cache. `ICache` holds only TTL-bound upstream answers; a future decision cache is a separate abstraction. `DnsServer::handle()` is orchestration scaffolding, not DNS wire-protocol code.

## Development Rules

* Keep changes in your ownership area; prefer small, reviewable commits (Conventional Commit subjects per CONTRIBUTING.md).
* Add real tests before claiming functionality. Core DoD: stable interface, focused tests, `-Wall -Wextra -Wpedantic` warning-free build, truthful `TODO`s.
* When changing the API spec, update `docs/api/contract.md` and the scaffold checks (`scripts/validate_openapi.py`, `agent/tests/test_contracts.py`).

## Verification

CI (Linux) runs, from the repo root:

```sh
cmake --preset default   # requires Ninja
cmake --build --preset default
ctest --preset default
python3 scripts/validate_openapi.py
python3 agent/tests/test_contracts.py
```

**This Windows host has no `cmake`/`ninja` on PATH.** Use the g++ fallback instead. Python is `python` here — `python3` on this machine resolves to a WindowsApps stub, not the real interpreter.

Local core tests (each file in `core/tests/` has its own `main()`, so build one exe per suite):

```sh
# suites: scaffold, cache, policy, configuration, dns_wire
g++ -std=c++20 -Wall -Wextra -Wpedantic -Icore/include \
  core/src/*.cpp core/tests/<suite>_test.cpp -o /tmp/<name>.exe && /tmp/<name>.exe
```

Validate the API/agent contracts with `python scripts/validate_openapi.py` and `python agent/tests/test_contracts.py`.

**Gotcha (Windows):** Application Control intermittently blocks freshly compiled unsigned exes ("An Application Control policy has blocked this file"). Workaround — recompile under a new filename and rerun; it passes.

## When in Doubt

1. Prefer the existing ownership boundary.
2. Do not modify `core/` or bypass the API.
3. Document/ask for the required interface change.
4. Ask Person 1 before crossing a boundary not already delegated.