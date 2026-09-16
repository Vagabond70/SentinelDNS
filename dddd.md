# Person 1 — C++ Core task list

Work in small, reviewable branches such as `core/cache-interface`.

- [x] Document `DnsServer::handle` ordering: normalized/validated input proceeds through policy, threat, cache, resolver, cache store, telemetry, and response. It remains orchestration scaffolding.
- [x] Add an in-memory `ICache` implementation (`MemoryCache`) with TTL expiry and FIFO/expired-first eviction; unit tests cover hit, miss, expiry, flush, eviction, record-type keying, replacement.
- [x] Define policy matching behavior (exact names, suffix/subdomain matching, longest-pattern precedence, allow-over-block, tie by listing order) and implement a concrete `PolicyEngine` with tests.
- [x] Implement versioned YAML/TOML configuration loading behind `IConfigurationSource` (`FileConfigurationSource`); validate required values, schema version, and test invalid input.
- [ ] Design DNS wire message parsing/serialization as a separate, tested module. Do not attach sockets yet.
- [ ] Add a UDP listener adapter that turns a parsed DNS query into `QueryContext` and serializes the core response.
- [ ] Implement an upstream resolver adapter with timeouts, bounded retries, and error mapping. Do not add cloud dependencies.
- [x] Define cache boundary: `ICache` holds TTL-bound upstream DNS answers only; blocked/security-generated responses and decisions are excluded. A decision cache, if needed, is separate.
- [ ] Add a minimal local telemetry sink and tests. Avoid recording sensitive client identifiers unnecessarily.
- [ ] Add unit tests for all failure paths and an integration test only once the listener exists.

## Definition of done for each task

The interface remains stable or its change is documented, the implementation has focused tests, the C++ build is warning-free, and unfinished behavior is marked with a truthful `TODO`.

## Next implementation for Person 1

Implement a focused in-memory `ICache` adapter that enforces answer TTL expiry and has hit, miss, expiry, and flush tests. Do not add security decision caching, DNS wire parsing, sockets, or persistent storage in this task.
