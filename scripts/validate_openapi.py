#!/usr/bin/env python3
"""Dependency-free structural validation for the bootstrap OpenAPI document."""
import json
from pathlib import Path
doc = json.loads(Path(__file__).parents[1].joinpath("api/openapi.yaml").read_text())
expected = {"/api/v1/status", "/api/v1/statistics", "/api/v1/events", "/api/v1/policies", "/api/v1/domains/{domain}", "/api/v1/test/upstream", "/api/v1/cache/flush"}
assert doc["openapi"].startswith("3."), "OpenAPI 3 required"
assert set(doc["paths"]) == expected, "path set drifted from the contract"
assert "SAFE_WRITE" not in json.dumps(doc), "SAFE_WRITE layer must stay retired"
for path, operations in doc["paths"].items():
    for method, operation in operations.items():
        if method in {"get", "post", "put", "delete"}:
            assert "x-permission" in operation, f"{path} {method} lacks permission"
            assert operation["x-permission"] in {"READ_ONLY", "PRIVILEGED"}, f"{path} {method} reintroduced SAFE_WRITE"
assert doc["paths"]["/api/v1/cache/flush"]["post"]["x-permission"] == "PRIVILEGED"
assert doc["paths"]["/api/v1/test/upstream"]["post"]["x-permission"] == "READ_ONLY"
assert doc["paths"]["/api/v1/policies"]["get"]["x-permission"] == "READ_ONLY"
assert "actions" not in "".join(doc["paths"]), "action proposal loop retired"
assert "ActionState" not in doc["components"]["schemas"], "action state machine retired"
assert doc["paths"]["/api/v1/cache/flush"]["post"]["requestBody"]["content"]["application/json"]["schema"]["$ref"] == "#/components/schemas/ApprovalMetadata"
assert "approval_token" in doc["components"]["schemas"]["ApprovalMetadata"]["required"]
print("OpenAPI scaffold contract is valid")