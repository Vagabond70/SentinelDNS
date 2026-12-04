# SentinelDNS working guide

Local-first, single-user DNS security agent. C++20 domain core (`sentineldns-core`) + Python
stdlib local control plane (`host/`) communicating via NDJSON over a 0600 Unix domain socket.

## Roles and ownership

Two developers work this repo:

* **Person 1 — C++ core:** `core/`. Do not implement, refactor, or debug it by default.
  Unfinished core work is *reported, not fixed*. Only cross the line when explicitly delegated.
* **Person 2 — agent/platform:** `agent/`, `host/`, `extension/`, `ui/`, `docs/`, `scripts/`, repo tooling.
* `api/` is a shared contract; Person 2 owns the spec. `tests/integration/` is shared.

Branches are `core/<topic>` / `agent/<topic>` / `api/<topic>` / `docs/<topic>` with
Conventional Commit subjects (see `CONTRIBUTING.md`). Core work is tracked in `dddd.md`, which
records the remaining unimplemented adapters.

## Verification (run from repo root)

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

Toolchain on this machine is complete: cmake 4.4, ninja, g++ 16, clang-format, Python 3.14.

`enable_testing()` is now called **both** in the top-level `CMakeLists.txt` and in
`core/CMakeLists.txt`. If you ever see `No tests were found!!!` while ctest exits 0, the
top-level call is what went missing — without it no `build/CTestTestfile.cmake` is generated
and every ctest invocation, including the one CI runs, silently tests nothing while looking
green. That bug shipped once; check it first if a suite goes missing.

Focused runs: `ctest --test-dir build -R core_cache_tests` (or `--dir build/core`, equivalent).
Each suite is its own executable with its own `main()`; there is no single aggregate test
binary. As of `f7e846d` all 10 registered suites compile and pass — the original 5 (scaffold,
cache, policy, configuration, dns_wire) plus udp_listener, ipc_server, resolver, telemetry,
and threat. `tests/integration/test_core_contract.py` is the Python harness that drives the
real binary over IPC and the DNS listener; it needs `build/core/sentineldns-core` to exist.
`dddd.md` has a Definition-of-Done per core task: stable interface, focused tests,
warning-free build, truthful `TODO`s. Note `-Wall -Wextra -Wpedantic` is `PRIVATE` to
`sentineldns_core`, so it covers `core/src/` but not test files or `main.cpp`.

There is no pre-commit config and no task runner (no Makefile/justfile) — C++ formatting is
unenforced. CI is a single job, `.github/workflows/ci.yml`: it bypasses the Ninja presets,
running `cmake -S . -B build` + `cmake --build build --parallel`, then ctest, then all five
Python checks (`validate_openapi.py`, `test_contracts.py`, `test_server.py`, `test_launch.py`,
`test_core_contract.py`). It has no lint or format step. Nothing verifies formatting or style except you.

## Core architecture contract

`DnsServer::handle` is orchestration scaffolding, not wire-protocol code. Fixed order:
`policy → threat → cache → resolve → cache store → telemetry`. A `BLOCK` decision from
either policy or threat must skip cache lookup **and** resolution **and** answer caching.
`core_scaffold_tests` enforces this; do not weaken it.

`ICache` holds only TTL-bound upstream answers. It must never hold allow/block/observe
decisions and must not be reused as a decision cache — that is a separate abstraction.

Also implemented (`core/src/`): `cache.cpp` (MemoryCache, TTL + expired-first/FIFO eviction,
injectable clock), `policy_engine.cpp` (exact + suffix match, longest pattern wins, ties by
listing order, case-insensitive with trailing-dot patterns stripped at construction, plus a
configurable unmatched-domain `default_decision`), `configuration.cpp` (YAML/TOML subset,
throws `runtime_error` on bad input), `dns_wire.cpp` (`parse_query` / `encode_query` /
`encode_response`, no sockets).

As of `8ff2739` the core is no longer a library only: `main.cpp` builds a runnable
`sentineldns-core`, and `udp_listener.cpp`, `ipc_server.cpp`, `resolver.cpp`, `telemetry.cpp`,
and `threat_engine.cpp` are implemented. It reads exactly one file (its bootstrap config) and
prints `ready <pid>` on stdout once both the DNS listener and the IPC socket are bound.

Known-open item in `core/`, Person 1's to fix: the UDP listener services the socket on one
thread, so a slow upstream stalls every other client. It is written up in `docs/reviews/`.
`ui/` is still empty, so the product has no UI. In `host/server.py`, `GET /api/v1/domains/{domain}`
and `POST /api/v1/test/upstream` are still stubbed to return 502 `unimplemented`. `host/launch.py`
and `scripts/sentineldns-net.sh` supervise the core and support `SIGHUP` policy reload.

The blocked-response wire format is still TODO: `encode_response` maps `BLOCK` to REFUSED
(rcode 5), which is provisional and not the final agreed denial shape. Keep that TODO
truthful — do not let it get deleted along with the surrounding review notes.

## API contract coupling

`api/openapi.yaml` is **JSON despite the `.yaml` extension** — `scripts/validate_openapi.py`
parses it with stdlib `json`. Adding or changing an operation means updating, together:

1. `api/openapi.yaml` (every operation needs `x-permission`)
2. `docs/api/contract.md`
3. `agent/tools/registry.py` (the tool list mirrors the API)
4. `agent/tests/test_contracts.py` — note `assert len(TOOLS) == 7` is a hardcoded tripwire
5. `scripts/validate_openapi.py` (asserts required paths and specific permissions)

Mismatched counts fail loudly, which is intended. `agent/tests/test_contracts.py` is bare
`assert` at module scope, not pytest — run it with plain `python3`, from any directory
(it fixes `sys.path` itself).

## Agent boundary

Policy changes are reviewed edits to `config/policies.yaml` made with the
`sentineldns-policy` skill, validated by its bundled script, and merged by a human — never
through the local API. The HTTP API (`api/openapi.yaml`) is read-only diagnostics plus one
`PRIVILEGED` operation, `POST /api/v1/cache/flush`, which requires a host-issued approval
token. The old `SAFE_WRITE` tier and the `PROPOSED → APPROVED → EXECUTING → COMPLETED |
FAILED` action loop are retired. `POST /api/v1/test/upstream` is `READ_ONLY` and must stay
non-mutating. Only the API host validates authorization and approval.

Never: read/modify C++ internals, edit system DNS or firewall config, touch system files, or
bypass the local API. Never claim an action succeeded without a real API result.

## Other gotchas

* `docs/development/setup.md` says to copy config to `config/local.yaml` and calls it ignored.
  It is not — `.gitignore` only covers `config/*.local.yaml`. Use the `*.local.yaml` suffix or
  do not commit it.
* **Do not run `clang-format -i` here.** `.clang-format` exists (LLVM, 2-space, 100 col) but
  the committed C++ does not follow it — `dns_wire.cpp` alone has ~107 violations at HEAD.
  The de-facto style is dense hand-formatting, several short statements per line. Match the
  surrounding code; reformatting buries real changes in noise. `.editorconfig` (2-space, LF,
  final newline) does hold.
* `config/example.yaml` documents the bootstrap shape the host writes for the core.
  `resolver.cpp` now reads `upstream_dns.address` / `upstream_dns.port` from it.
* The C++ core is an out-of-process child supervised by the control-plane host over local IPC;
  the core owns DNS runtime state exclusively and the host owns all filesystem access. The core
  reads exactly one file (its own bootstrap config) — never the policy rules file, which the
  host parses and pushes over IPC. `PolicyConfig::rules_file` is gone (`IpcConfig::socket_path`
  replaced it). The IPC
  wire contract is `docs/api/ipc.md` (NDJSON over a 0600 Unix domain socket).
