from src.contracts import Permission, ToolDefinition
# Policy changes are not API tools: they are reviewed edits to config/policies.yaml
# made with the sentineldns-policy skill, parsed by the host, and pushed to the core
# over IPC. The API below is read-only diagnostics plus one gated privileged op.
TOOLS = [
 ToolDefinition("get_status",Permission.READ_ONLY,"GET","/api/v1/status"), ToolDefinition("get_statistics",Permission.READ_ONLY,"GET","/api/v1/statistics"), ToolDefinition("get_recent_events",Permission.READ_ONLY,"GET","/api/v1/events"), ToolDefinition("get_policy",Permission.READ_ONLY,"GET","/api/v1/policies"), ToolDefinition("check_domain",Permission.READ_ONLY,"GET","/api/v1/domains/{domain}"), ToolDefinition("test_upstream",Permission.READ_ONLY,"POST","/api/v1/test/upstream"), ToolDefinition("flush_cache",Permission.PRIVILEGED,"POST","/api/v1/cache/flush",True)]