# Architecture

The C++ `core` is a portable domain layer. `DnsServer` coordinates injected `IPolicyEngine`, `ICache`, `IResolver`, `IThreatEngine`, and `ITelemetry` adapters. It has no HTTP, LLM, database, or OS configuration dependency. `IConfigurationSource` keeps parsing outside the domain layer.

The local control plane is specified before it is implemented in `api/openapi.yaml`. The agent can only call that API through its tool registry. This keeps provider-specific model adapters and prompts out of the C++ core.

`flush_cache` is intentionally privileged. Other policy mutations are safe writes: bounded local state changes validated by the API host. The future API host, rather than the agent, owns authorization, validation, audit records, and all filesystem access.

## Decisions

- Local-first: bind control APIs to loopback by default; no cloud dependency.
- Contract first: version API and configuration from day one.
- Composition over inheritance: narrow interfaces enable fakes in unit tests.
- No resolver behavior is implied by placeholder responses; each is marked TODO.
