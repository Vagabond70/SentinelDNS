# Security model

SentinelDNS is single-user and local-first, but local APIs still require deliberate authorization.

| Level | Meaning | Examples |
| --- | --- | --- |
| `READ_ONLY` | No state change. | status, events, statistics, domain check |
| `SAFE_WRITE` | Validated, bounded application-state change. | policy CRUD, action proposal |
| `PRIVILEGED` | Disruptive or sensitive action; explicit approval required for every invocation. | cache flush |

`POST /api/v1/test/upstream` is `READ_ONLY`; it does not modify SentinelDNS. Mutating agent actions advance only through `PROPOSED`, `APPROVED`, `EXECUTING`, `COMPLETED`, or `FAILED`. Privileged calls carry approval metadata that the host independently verifies.

The agent must submit actions only through registered API tools. It must never modify C++ memory, repositories, configuration/system files, services, firewall settings, or DNS settings directly. The API host must independently enforce permissions and record approval; a model-provided claim is never sufficient.

Do not commit secrets. Use local ignored configuration overrides or the platform secret facility when one is introduced.
