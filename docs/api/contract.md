# Local API contract

`api/openapi.yaml` is JSON-formatted YAML so it can be validated with the standard Python library during bootstrap. It is the source of truth for the future local API server, UI, and agent tools. Every operation has `x-permission`; API implementations must enforce it rather than treating it as documentation.

`POST /api/v1/test/upstream` is `READ_ONLY`: it probes supplied details and never changes configured upstream state. A future upstream configuration operation must be separate and mutating.

Mutating agent work is represented as an action: `PROPOSED`, `APPROVED`, `EXECUTING`, then `COMPLETED` or `FAILED`. `ActionProposal`, `Action`, and `ApprovalMetadata` provide the lightweight contract. Privileged operations require approval metadata, but only the API host validates authorization, explicit approval, and state transitions; an LLM cannot self-approve.
