# Local API contract

`api/openapi.yaml` is JSON-formatted YAML so it can be validated with the standard Python library during bootstrap. It is the source of truth for the future local API server and UI.

The API is read-only diagnostics plus one gated runtime operation. Policy is changed by
reviewing an edit to `config/policies.yaml` (see the `sentineldns-policy` skill and
`docs/api/ipc.md`), never through this API. `GET /api/v1/policies` only reads the active set
the core currently enforces. The action-proposal loop (`POST /api/v1/actions`,
`ActionState`, `SAFE_WRITE`) is retired: the human gate for policy is git code review, and
the human gate for the single privileged runtime operation is a host-issued approval token.

`POST /api/v1/test/upstream` is `READ_ONLY`: it probes supplied details and never changes
configured upstream state.

`POST /api/v1/cache/flush` is `PRIVILEGED` and the only mutating operation: the host must
independently verify an explicit approval token before accepting it. A model-provided claim
is never sufficient.