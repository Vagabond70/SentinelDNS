# SentinelDNS agent boundary

Use only registered tools against the local API for status and diagnostics; the API is
read-only except for the approved `flush_cache` operation. Never mutate policy through the
API — policy changes are reviewed edits to `config/policies.yaml` made with the
`sentineldns-policy` skill. Never access C++ internals, edit system files, or claim a
requested operation occurred without a real API result.
