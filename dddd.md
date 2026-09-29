# Person 1 — C++ Core task list

Work in small, reviewable branches such as `core/cache-interface`.

- [x] Document `DnsServer::handle` ordering: normalized/validated input proceeds through policy, threat, cache, resolver, cache store, telemetry, and response. It remains orchestration scaffolding.
- [x] Add an in-memory `ICache` implementation (`MemoryCache`) with TTL expiry and FIFO/expired-first eviction; unit tests cover hit, miss, expiry, flush, eviction, record-type keying, replacement.
- [x] Define policy matching behavior (exact names, suffix/subdomain matching, longest-pattern precedence, allow-over-block, tie by listing order) and implement a concrete `PolicyEngine` with tests.
- [x] Implement versioned YAML/TOML configuration loading behind `IConfigurationSource` (`FileConfigurationSource`); validate required values, schema version, and test invalid input.
- [x] Design DNS wire message parsing/serialization as a separate, tested module. Do not attach sockets yet. (`parse_query` / `encode_query` / `encode_response` in `dns_wire.cpp`, no sockets.)
- [ ] Add a UDP listener adapter that turns a parsed DNS query into `QueryContext` and serializes the core response.
- [ ] Implement an upstream resolver adapter with timeouts, bounded retries, and error mapping. Do not add cloud dependencies.
- [x] Define cache boundary: `ICache` holds TTL-bound upstream DNS answers only; blocked/security-generated responses and decisions are excluded. A decision cache, if needed, is separate.
- [ ] Add a minimal local telemetry sink and tests. Avoid recording sensitive client identifiers unnecessarily.
- [ ] Replace `PolicyConfig::rules_file` with an IPC socket path in `CoreConfiguration`, and drop the core-side policy *file source* idea in favour of a policy *sink* fed over IPC. The control-plane host owns all filesystem access; the core reads only its own bootstrap config. Update `configuration.cpp` and `configuration_test.cpp` with it.
- [ ] Make the unmatched-domain decision configurable. `IPolicyEngine` currently hardcodes "No match allows"; study-only mode requires "no match blocks" for the chosen `default` in the policy file. Decide how the default reaches a `PolicyEngine` (constructor argument or pushed with the rule set) — this is a documented interface change. `Policy` also needs to carry the file's `reason` as its audit label (it has `id` today, but the file schema defines `action`, `pattern`, `reason`).
- [ ] Implement the IPC server per `docs/api/ipc.md`: read-only single bootstrap file passed as `sentineldns-core <path>`, bind `ipc.socket_path` (`0600`), print `ready <pid>`, NDJSON framing with a 1 MiB cap and byte-ordered servicing, `hello` handshake with `bad_version`, `policy.set`/`policy.get`, `status.get`, `stats.get` monotonic counters, `cache.flush`, `shutdown` (unlink socket, exit 0), and `malformed_policy` rejections that keep the connection alive. Drive the socket directly in tests.
- [ ] Add unit tests for all failure paths and an integration test only once the listener exists.

## Definition of done for each task

The interface remains stable or its change is documented, the implementation has focused tests, the C++ build is warning-free, and unfinished behavior is marked with a truthful `TODO`.

## Contract changes from the security review

A review of the implemented modules changed two documented behaviours. Both are covered by
focused tests and preserve the public interface except for one additive error value.

- `PolicyEngine` now matches case-insensitively and drops a pattern's trailing dot. Matching
  had been case-sensitive, so `ADS.EXAMPLE.COM` bypassed a rule for `ads.example.com`, and a
  fully-qualified pattern such as `ads.example.com.` never matched anything. This corrects the
  header comment, which already promised that "the DNS adapter normalizes the domain" — no such
  normalization existed.
- `parse_query` rejects `qdcount != 1` (`DnsWireError::unsupported_question_count`, a new
  additive enumerator) instead of answering only the first question of a multi-question packet.
  It also now rejects compression pointers that do not reference an earlier name, per RFC 1035
  4.1.4.

## Next implementation for Person 1

Add the UDP listener adapter: bind the configured `listen_address`/`listen_port`, convert a
parsed packet into a `QueryContext` that normalizes and validates the domain before calling
`DnsServer::handle`, and serialize the result. This is what unblocks `tests/integration/` and
the first runnable binary. Do not add persistent storage or cloud dependencies.

`resolver.cpp` and `threat_engine.cpp` are still stubs returning `{}`, and `telemetry.cpp` has
no sink. The blocked-response wire format is still TODO: `encode_response` maps `BLOCK` to
REFUSED (rcode 5), which is provisional and not the final agreed denial shape.
