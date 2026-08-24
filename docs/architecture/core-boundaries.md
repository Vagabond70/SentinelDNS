# Core boundaries

Person 1 starts in `core/include/sentineldns/`. Preserve the interfaces while adding concrete adapters beneath `core/src/`: cache, policy source, resolver transport, telemetry sinks, and then DNS listener/wire parsing. Keep OS/network side effects at adapter edges and add focused tests beside them.

`DnsServer::handle` is orchestration scaffolding, not a protocol implementation. A DNS adapter must normalize and validate before calling it. Its fixed ordering is policy, threat, cache, resolver, cache store, telemetry. Policy or threat `BLOCK` must prevent both lookup/resolution and answer caching.

`ICache` contains only TTL-respecting `DnsAnswer` data from upstream resolution. It does not hold `ALLOW`, `BLOCK`, or `OBSERVE` decisions, and must not be used as a future security/decision cache. `ALLOW` and `OBSERVE` continue to answer resolution; `BLOCK` returns an eventual DNS-layer denial response with no upstream answer. The exact wire-format denial remains TODO.
