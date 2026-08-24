# Security model

SentinelDNS is single-user and local-first, but local APIs still require deliberate authorization.

| Level | Meaning | Examples |
| --- | --- | --- |
| `READ_ONLY` | No state change. | status, events, statistics, domain check |
| `SAFE_WRITE` | Validated, bounded application-state change. | policy CRUD, upstream test |
| `PRIVILEGED` | Disruptive or sensitive action; explicit approval required for every invocation. | cache flush |

The agent must submit actions only through registered API tools. It must never modify C++ memory, repositories, configuration/system files, services, firewall settings, or DNS settings directly. The API host must independently enforce permissions and record approval; a model-provided claim is never sufficient.

Do not commit secrets. Use local ignored configuration overrides or the platform secret facility when one is introduced.
