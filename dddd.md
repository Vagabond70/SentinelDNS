# Person 1 — C++ Core task list

Work in small, reviewable branches such as `core/cache-interface`.

- [ ] Confirm and document `DnsServer::handle` ordering, especially whether threat assessment happens before upstream resolution in the final design.
- [ ] Add an in-memory `ICache` implementation with explicit TTL and eviction semantics; add unit tests for hit, miss, expiry, and flush.
- [ ] Define policy matching behavior (exact names, suffixes, precedence, allow-over-block rules) and implement a concrete `IPolicyEngine` with tests.
- [ ] Implement versioned YAML/TOML configuration loading behind `IConfigurationSource`; validate all required values and test invalid input.
- [ ] Design DNS wire message parsing/serialization as a separate, tested module. Do not attach sockets yet.
- [ ] Add a UDP listener adapter that turns a parsed DNS query into `QueryContext` and serializes the core response.
- [ ] Implement an upstream resolver adapter with timeouts, bounded retries, and error mapping. Do not add cloud dependencies.
- [ ] Decide cache keys and safe response caching rules, then connect the cache adapter to the server pipeline.
- [ ] Add a minimal local telemetry sink and tests. Avoid recording sensitive client identifiers unnecessarily.
- [ ] Add unit tests for all failure paths and an integration test only once the listener exists.

## Definition of done for each task

The interface remains stable or its change is documented, the implementation has focused tests, the C++ build is warning-free, and unfinished behavior is marked with a truthful `TODO`.
