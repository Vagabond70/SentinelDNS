# Core boundaries

Person 1 starts in `core/include/sentineldns/`. Preserve the interfaces while adding concrete adapters beneath `core/src/`: cache, policy source, resolver transport, telemetry sinks, and then DNS listener/wire parsing. Keep OS/network side effects at adapter edges and add focused tests beside them.

`DnsServer::handle` is orchestration scaffolding, not a protocol implementation. Decide and document cache/Threat ordering and response semantics before making it authoritative.
