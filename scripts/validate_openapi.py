#!/usr/bin/env python3
"""Dependency-free structural validation for the bootstrap OpenAPI document."""
import json
from pathlib import Path
doc = json.loads(Path(__file__).parents[1].joinpath("api/openapi.yaml").read_text())
expected = {"/api/v1/status", "/api/v1/statistics", "/api/v1/events", "/api/v1/policies", "/api/v1/policies/{id}", "/api/v1/domains/{domain}", "/api/v1/test/upstream", "/api/v1/cache/flush", "/api/v1/actions"}
assert doc["openapi"].startswith("3."), "OpenAPI 3 required"
assert expected <= set(doc["paths"]), "missing required path"
for path, operations in doc["paths"].items():
    for method, operation in operations.items():
        if method in {"get", "post", "put", "delete"}: assert "x-permission" in operation, f"{path} {method} lacks permission"
assert doc["paths"]["/api/v1/cache/flush"]["post"]["x-permission"] == "PRIVILEGED"
assert doc["paths"]["/api/v1/test/upstream"]["post"]["x-permission"] == "READ_ONLY"
assert doc["paths"]["/api/v1/cache/flush"]["post"]["requestBody"]["content"]["application/json"]["schema"]["$ref"] == "#/components/schemas/ApprovalMetadata"
assert set(["PROPOSED", "APPROVED", "EXECUTING", "COMPLETED", "FAILED"]) <= set(doc["components"]["schemas"]["ActionState"]["enum"])
print("OpenAPI scaffold contract is valid")
