# Local API contract

`api/openapi.yaml` is JSON-formatted YAML so it can be validated with the standard Python library during bootstrap. It is the source of truth for the future local API server, UI, and agent tools. Every operation has `x-permission`; API implementations must enforce it rather than treating it as documentation.
