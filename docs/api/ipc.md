# Core IPC wire contract (v1)

The C++ core is an out-of-process child supervised by the control-plane host. It talks to
the host over a Unix domain socket using newline-delimited JSON. This document is the
contract: the core implements the serving side, the host implements the client side, and
`tests/integration/` exercises both against it. This is a core↔api crossing; both
developers acknowledge changes to it.

The policy file feeding this contract is `config/policies.yaml` (schema in
`.opencode/skills/sentineldns-policy/SKILL.md`). The host validates it with
`.opencode/skills/sentineldns-policy/scripts/validate_policies.py` before any `policy.set`,
and never sends a rule set that fails validation.

## Bootstrap

The host writes a bootstrap config file with the shape of `config/example.yaml`
(`schema_version`, `server.listen_address`, `server.listen_port`, `ipc.socket_path`, plus
upstream/cache/telemetry/logging as implemented) and spawns the core as:

    sentineldns-core --config <bootstrap-path>

The core reads exactly one file: this bootstrap config. It never opens any other file.

Startup sequence:

1. Core reads the bootstrap config; insufficient or invalid fields are fatal.
2. Core binds the DNS listener (`server.listen_address:server.listen_port`) and creates the
   IPC socket at `ipc.socket_path`.
3. Only after both exist, the core prints exactly one line to stdout: `ready <pid>`.  Any
   earlier line `fatal <message>` (followed by a non-zero exit) means bootstrap failed.
4. The host waits for `ready` before connecting. It may pre-unlink a stale socket at
   `ipc.socket_path` before spawn.

The host never polls for the socket and never parses DNS answers out of the core's stdout.
`ready`/`fatal` are the only stdout contract.

## Transport

- Unix domain stream socket (`SOCK_STREAM`), path from `ipc.socket_path`. Default when the
  host does not set it: `$XDG_RUNTIME_DIR/sentineldns/core.sock`.
- The socket directory must be created `0700` and the socket `0600`. No TLS: the socket's
  file mode is the access control, same-user only, matching the single-user design.
- Framing: one UTF-8 JSON message per line, terminated by a single `\n`. JSON encodes any
  embedded newlines as escapes, so `\n` never occurs inside a message.
- Maximum message length: 1 MiB. A line longer than that is protocol abuse; the receiver
  drops the connection.
- A message that is not valid JSON, or whose `payload` does not satisfy the stated shape, is
  rejected per message. A reject never kills the connection unless framing or a size cap is
  violated.
- The core services the socket sequentially in arrival order. The host may pipeline
  (send several requests) but each request must be written in one `send` and responses come
  back in request order. The host must use a single writer.

## Envelope and correlation

Every request carries a monotonically increasing number `id` chosen by the host. Responses
echo it. Async pushes carry no `id` and are identified by `"type":"event"`.

Request:

    {"v":1,"id":5,"type":"stats.get"}

Response (ok):

    {"v":1,"id":5,"ok":true,"payload":{...}}

Response (error):

    {"v":1,"id":5,"ok":false,"payload":{"code":"malformed_policy","message":"default missing"}}

Event push:

    {"v":1,"type":"event","payload":{"kind":"blocked","domain":"ads.example.com","decision":"block","ts":"2026-01-01T00:00:00Z"}}

`v` is the protocol version, currently `1`. `type` is required on all messages. Matching is
by `id` only; the host never assumes a response is for the most recent request.

## Handshake

1. Host connects and sends `hello` with the protocol version it speaks:
   `{"v":1,"id":1,"type":"hello","payload":{"protocol_version":1}}`.
2. Core replies `{"v":1,"id":1,"ok":true}` when the version matches, or
   `ok:false` with `code` `bad_version` before closing.
3. No other request is serviced before a successful `hello`.

## Messages

`default` and `rules` below use exactly the `config/policies.yaml` schema:
`default` is `allow` or `block`; a rule is `action` (`allow`/`block`/`observe`), `pattern`
(lowercase FQDN, no wildcard), and `reason` (non-empty string).

### `policy.set` — full replace of the active rule set

Request payload:

    {"default":"block","rules":[{"action":"allow","pattern":"khanacademy.org","reason":"..."}]}

- Semantics: the supplied set replaces the entire active policy. There is no per-id diff.
- Core applies a same-shape structural check. A missing `default`, a bad `action`, a
  non-lowercase or single-label `pattern`, or an empty `reason` is `malformed_policy`.
  The core does not run category-level semantic checks; the host's validator is
  authoritative for those before the push.
- Success commits the set and answers `ok`. The pushed set is read by every subsequent
  query; it is not written to any file by the core.

### `policy.get` — read back the active rule set

Answer payload is the `policy.set` request shape. Used by the host for reconciliation and
audit; must always return the last committed set.

### `status.get`

Answer payload: `{"listening":true,"uptime_seconds":123}`.

### `stats.get`

Answer payload:

    {"queries_total":123,"blocked_total":4,"cache_hits":10,"cache_misses":7,"resolver_errors":0}

Counters are monotonic since start. Not implemented yet, they report `0`; the core is not
to invent behavior behind these numbers.

### `events.get`

Answer payload is an array like the `event` push payloads shown above, most recent first.
The precise retention and schema of threat events is TODO while `threat_engine.cpp` is a
stub; until then it is an empty array.

### `cache.flush`

No payload. The core clears its TTL-bound answer cache and answers `ok`. The host is
responsible for the `PRIVILEGED` gate and explicit approval before sending this.

### `shutdown`

No payload. The core answers `ok`, unlinks `ipc.socket_path`, closes the DNS listener, and
exits `0`. If the core has not exited within ~5 s the host may SIGKILL it; the host must
remove a stale socket file before the next spawn.

## Error codes

- `bad_version` — handshake version mismatch; the core closes after responding.
- `invalid_message` — unparseable JSON, unknown `type`, missing `id`.
- `malformed_policy` — a valid envelope whose policy payload fails the structural check.
- `not_found` — request for data that does not exist (reserved; nothing uses it yet).
- `internal` — core fault; the core should still answer and keep serving.

## Non-goals

- No binary frames, no compression, no TLS. Revisit only if a future LAN mode changes the
  trust domain (and then the auth layer, not the framing, is the hard part).
- No partial policy diffs in v1; whole-set replaces keep the cache-free semantics simple.
- The core never initiates messages other than `event` pushes and does not reconnect if the
  host disconnects; the host supervises and restarts.

## Conformance

`tests/integration/` (shared) must cover, once the core binary exists: create-from-scratch
bootstrap via a host-written file, `ready` parse, `hello` then `bad_version` (with version
`999`), `policy.set` + `policy.get` round-trip, `malformed_policy` rejection that keeps the
connection alive, `stats.get` monotonic counters, `cache.flush`, and `shutdown` followed by
a successful respawn.