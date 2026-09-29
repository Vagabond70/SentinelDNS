#!/usr/bin/env python3
"""Validate SentinelDNS config/policies.yaml against the sentineldns-policy schema.

Stdlib only. Implements the narrow schema (`default` + flat three-field rules) on
purpose; anything outside it (anchors, flow lists, quoting, unknown keys) is an
error because the future host parser inherits this file as its contract.
"""
import re
import sys
from pathlib import Path

ACTIONS = {"allow", "block", "observe"}
PATTERN_RE = re.compile(
    r"(?=[a-z0-9.-]{1,253}$)[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)+"
)

path = sys.argv[1] if len(sys.argv) > 1 else "config/policies.yaml"
if not Path(path).exists():
    print(f"{path}: cannot open policy rules file")
    sys.exit(1)

errors: list[str] = []
warnings: list[str] = []
default_mode: str | None = None
expect_rules = False
in_rule = False
seen_rules_key = False
cur: dict[str, object] = {}
rules: list[dict] = []
lines = Path(path).read_text().splitlines()


def fail(line: int, msg: str) -> None:
    errors.append(f"{path}:{line}: {msg}")


def warn(line: int, msg: str) -> None:
    warnings.append(f"{path}:{line}: warning: {msg}")


for n, raw in enumerate(lines, start=1):
    line = raw.rstrip()
    if line.strip() == "" or line.lstrip().startswith("#"):
        continue
    if not expect_rules and line.startswith("default: "):
        value = line[9:].strip()
        if value not in {"allow", "block"}:
            fail(n, f"invalid default {value!r}; expected allow or block")
        default_mode = value
        continue
    if line == "rules:":
        if seen_rules_key:
            fail(n, "duplicate `rules:` key")
        expect_rules = True
        seen_rules_key = True
        continue
    if not expect_rules:
        fail(n, f"unsupported line before `rules:`: {line!r}")
        continue
    if line.startswith("  - "):
        if in_rule:
            rules.append(cur)
        key, _, value = line[4:].partition(":")
        if key != "action" or value.strip() == "":
            fail(n, "expected `  - action: <allow|block|observe>`")
        cur = {"n": n, "action": value.strip()}
        in_rule = True
        continue
    if in_rule and line.startswith("    "):
        key, _, value = line[4:].partition(":")
        key = key.strip()
        if key not in ("pattern", "reason"):
            fail(n, f"unsupported rule field: {key!r}")
            continue
        if value.strip() == "":
            fail(n, f"{key} must not be empty")
        cur[key] = value.strip()
        continue
    fail(n, f"unsupported line: {line!r}")
if in_rule:
    rules.append(cur)

if default_mode is None:
    fail(1, "missing top-level `default:` key (expected allow or block)")
if not seen_rules_key:
    fail(1, "missing top-level `rules:` key")
if default_mode == "block" and not any(r.get("action") == "allow" for r in rules):
    fail(0, "default: block requires at least one allow rule; an empty allowlist blocks everything")

seen: dict[str, tuple[str, int]] = {}
rendered: list[str] = []
for r in rules:
    n, action = r["n"], r["action"]
    if action not in ACTIONS:
        fail(n, f"invalid action {action!r}; expected one of {sorted(ACTIONS)}")
    pattern = r.get("pattern", "")
    if not PATTERN_RE.fullmatch(pattern) or "://" in pattern or ".." in pattern:
        fail(n, f"invalid pattern {pattern!r}; use a lowercase FQDN with at least one dot")
    if "xn--" not in pattern and any(c.isupper() for c in pattern):
        fail(n, f"pattern {pattern!r} must be lowercase (use punycode for IDN)")
    if "reason" not in r or not str(r.get("reason", "")).strip():
        fail(n, f"rule for {pattern!r} is missing a non-empty reason")
    prev = seen.get(pattern)
    if prev:
        if prev[0] == action:
            fail(n, f"duplicate of earlier rule (line {prev[1]}): {action} {pattern}")
        else:
            fail(n, f"conflict: {pattern!r} is already {prev[0]} (line {prev[1]}), not {action}")
    else:
        seen[pattern] = (action, n)
    if default_mode == "block" and action == "block":
        warn(n, f"rule for {pattern!r} is redundant under default: block")
    rendered.append(f"  [{len(rendered)+1}] {action:<7} {pattern:<40} (line {n})")

if warnings:
    print("\n".join(warnings))
if errors:
    print("\n".join(errors))
    print("validation FAILED")
    sys.exit(1)

print(f"{path}: default {default_mode}, {len(rules)} rule(s) total")
print("\n".join(rendered))
print("validation OK")