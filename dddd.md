# Person 1 — C++ Core task list

Work in small, reviewable branches such as `core/cache-interface`.

- [x] Document `DnsServer::handle` ordering: normalized/validated input proceeds through policy, threat, cache, resolver, cache store, telemetry, and response. It remains orchestration scaffolding.
- [x] Add an in-memory `ICache` implementation (`MemoryCache`) with TTL expiry and FIFO/expired-first eviction; unit tests cover hit, miss, expiry, flush, eviction, record-type keying, replacement.
- [x] Define policy matching behavior (exact names, suffix/subdomain matching, longest-pattern precedence, allow-over-block, tie by listing order) and implement a concrete `PolicyEngine` with tests.
- [x] Implement versioned YAML/TOML configuration loading behind `IConfigurationSource` (`FileConfigurationSource`); validate required values, schema version, and test invalid input.
- [x] Design DNS wire message parsing/serialization as a separate, tested module. Do not attach sockets yet. (`parse_query` / `encode_query` / `encode_response` in `dns_wire.cpp`, no sockets.)
- [x] Add a UDP listener adapter that turns a parsed DNS query into `QueryContext` and serializes the core response.
- [x] Implement an upstream resolver adapter with timeouts, bounded retries, and error mapping. Do not add cloud dependencies.
- [x] Define cache boundary: `ICache` holds TTL-bound upstream DNS answers only; blocked/security-generated responses and decisions are excluded. A decision cache, if needed, is separate.
- [x] Add a minimal local telemetry sink (`MemoryTelemetry`) with counter tracking and event ring-buffer retention.
- [x] Replace `PolicyConfig::rules_file` with an IPC socket path in `CoreConfiguration`, and drop the core-side policy *file source* idea in favour of a policy *sink* fed over IPC. The control-plane host owns all filesystem access; the core reads only its own bootstrap config. Update `configuration.cpp` and `configuration_test.cpp` with it.
- [x] Make the unmatched-domain decision configurable. `IPolicyEngine` supports configurable `default_decision` (`allow`/`block`) and `Policy` struct carries `reason` for audit logging.
- [x] Implement the IPC server per `docs/api/ipc.md`: read-only single bootstrap file passed as `sentineldns-core --config <path>`, bind `ipc.socket_path`, print `ready <pid>`, NDJSON framing with a 1 MiB cap, `hello` handshake, `policy.set`/`policy.get`, `domains.check`, `status.get`, `stats.get`, `cache.flush`, `shutdown`.
- [x] Add unit tests for failure paths, UDP listener, IPC server, resolver, telemetry, and threat engine.

## Definition of done for each task

The interface remains stable or its change is documented, the implementation has focused tests, the C++ build is warning-free, and unfinished behavior is marked with a truthful `TODO`.

## Status

All Person 1 C++ Core tasks are complete! The core binary (`sentineldns-core`) is fully runnable, tested, and ready for control-plane host supervision over IPC.
