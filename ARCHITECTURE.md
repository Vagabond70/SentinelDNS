# Architecture

The C++ `core` is a portable domain layer. `DnsServer` coordinates injected `IPolicyEngine`, `IThreatEngine`, `ICache`, `IResolver`, and `ITelemetry` adapters. It has no HTTP, LLM, database, or OS configuration dependency. `IConfigurationSource` keeps parsing outside the domain layer.

The intended lifecycle is: receive query → normalize/validate at the DNS adapter boundary → policy evaluation → threat assessment → cache lookup → resolver → cache store → telemetry → response. `DnsServer::handle` is orchestration scaffolding, not DNS wire/protocol implementation. A policy or threat `BLOCK` ends processing before cache or upstream resolution.

`ICache` stores only TTL-bound upstream DNS answers. It never stores a security decision or a blocked/generated response; a future decision cache must be a separate abstraction. `ALLOW` resolves normally, `BLOCK` eventually produces a standards-appropriate DNS denial response (wire choice remains TODO), and `OBSERVE` resolves normally while recording the security observation.

The local control plane is specified before it is implemented in `api/openapi.yaml`. The agent can only call that API through its tool registry. This keeps provider-specific model adapters and prompts out of the C++ core.

`flush_cache` is intentionally privileged and includes host-verified approval metadata. `POST /api/v1/test/upstream` is read-only. Mutating agent actions follow `PROPOSED → APPROVED → EXECUTING → COMPLETED` (or `FAILED`); the API host, rather than the agent, owns authorization, validation, audit records, and all filesystem access.

## Decisions

- Local-first: bind control APIs to loopback by default; no cloud dependency.
- Single user on one machine first. LAN and multi-user are deferred: there is no
  authentication in `api/openapi.yaml`, so a network-reachable control plane would have no
  access control at all. A later LAN design needs an auth layer and per-user approval binding.
- Out-of-process core: the C++ DNS core runs as a supervised child process of the local
  control-plane host and talks to it over a local IPC interface. DNS runtime state — cache,
  policy set, resolution, upstream — is owned exclusively by the C++ core. The host owns
  authorization, approval, audit, and filesystem access. Neither side reaches into the other.
  The core reads exactly one file, its own bootstrap config, because it must know its bind
  address and the IPC socket path before the channel exists. Everything else crosses the IPC.
  Policy rules are pushed host → core; the core never opens the rules file.
- Contract first: version API and configuration from day one.
- Composition over inheritance: narrow interfaces enable fakes in unit tests.
- No resolver behavior is implied by placeholder responses; each is marked TODO.
