# Core boundaries

Person 1 starts in `core/include/sentineldns/`. Preserve the interfaces while adding concrete adapters beneath `core/src/`: cache, resolver transport, telemetry sinks, and then DNS listener/wire parsing. Keep OS/network side effects at adapter edges and add focused tests beside them.

The core is an out-of-process process supervised by the control-plane host. It reads **exactly one file — its own bootstrap config** (DNS bind address/port and the IPC socket path) — and nothing else. Policy rules, the upstream resolver, and every user-facing config file are owned by the host and arrive over IPC. Do not add a core-side *policy file source*; the core needs a policy *sink* that accepts a rule set pushed by the host. `PolicyConfig::rules_file` is a leftover from the pre-IPC design and is scheduled for removal.

`DnsServer::handle` is orchestration scaffolding, not a protocol implementation. A DNS adapter must normalize and validate before calling it. Its fixed ordering is policy, threat, cache, resolver, cache store, telemetry. Policy or threat `BLOCK` must prevent both lookup/resolution and answer caching.

`ICache` contains only TTL-respecting `DnsAnswer` data from upstream resolution. It does not hold `ALLOW`, `BLOCK`, or `OBSERVE` decisions, and must not be used as a future security/decision cache. `ALLOW` and `OBSERVE` continue to answer resolution; `BLOCK` returns an eventual DNS-layer denial response with no upstream answer. The exact wire-format denial remains TODO.
