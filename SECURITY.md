# Security model

SentinelDNS is single-user and local-first, but local APIs still require deliberate authorization.

| Level | Meaning | Examples |
| --- | --- | --- |
| `READ_ONLY` | No state change. | status, statistics, events, active policy, domain check, upstream test |
| `PRIVILEGED` | Disruptive runtime action; explicit host-issued approval required for every invocation. | cache flush |

Policy is not changed through the API. It is changed by reviewing an edit to
`config/policies.yaml`: git history is the audit trail and merge review is the human gate,
the same guarantee the retired `PROPOSED → APPROVED → EXECUTING → COMPLETED`/`FAILED` action
loop existed to provide. The control-plane host validates the file with the bundled
validator and pushes it to the core over IPC (`docs/api/ipc.md`).

`POST /api/v1/test/upstream` is `READ_ONLY`; it does not modify SentinelDNS. `POST
/api/v1/cache/flush` is the only mutating HTTP operation and requires host-verified explicit
approval.

No agent or coding agent may mutate policy through the local API, modify C++ memory, edit
system DNS or firewall configuration, or touch system files. The API host, not any model,
enforces permissions and verifies approval; a model-provided claim is never sufficient.

Do not commit secrets. Use local ignored configuration overrides or the platform secret facility when one is introduced.